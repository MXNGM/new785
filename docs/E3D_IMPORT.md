# Modele 785 (`.785m`) i translator E3D → 785

Instrukcja do wdrożenia. Opisuje własny format modeli gry (`.785m`), narzędzie
`tools/e3d_convert.py` (E3D z MaSzyny → `.785m` + DDS) i podpięcie do silnika.
Stan (2026-12-09): zrobione inaczej niż w § 3–5: import w C++ w grze (`engine/assets/src/e3d_import.cpp`), prostszy `.785m` (`model785.hpp`), bez Pythona. Szczegóły w `docs/DECISIONS.md`. Reszta dokumentu opisuje format E3D (nadal aktualny).

Źródło wiedzy o E3D: wiki.eu07.pl „Format E3D” (oldid 26378) i pomiary na
`I:\MaSZyna\dynamic\pkp\sm42_v1\6d.e3d` (wyniki w § 2.6).

**Folder `I:\MaSZyna` jest tylko do odczytu.** Translator nigdy nie zapisuje w nim plików.
Wyniki trafiają do `assets/mods/...` w repo. Licencja modeli MaSzyny: przed publikacją moda
sprawdzić, czy można je rozpowszechniać (do `docs/roadmap/M+.md`, jeśli niejasne).

---

## 1. Po co własny format, a nie `.glb`

Obecny `loadGltf` (`engine/assets/src/gltf.cpp`) wlicza transformacje w wierzchołki i scala
geometrię według materiału. Dla scenerii to dobre, ale pojazd potrzebuje:
- **nazwanych, ruchomych węzłów**: koła, wózki, pantografy, drzwi, wycieraczki, wskazówki;
- **przełączanych części** (`*_on` / `*_off`: lampy, sygnały);
- **tekstur wymiennych** (skórki, numery lokomotyw);
- **odległości LOD** dla węzła;
- **punktów świateł i dymu**.

`.785m` to binarny plik z sekcjami, jak kafel `.785t` (`te/world/tile_file.hpp`). Wierzchołek
ma 20 B, dokładnie tak jak na GPU, więc nie trzeba go przeliczać przy wczytaniu.

---

## 2. Format E3D (to, czego potrzebuje translator)

### 2.1 Kromki
Little-endian. Kromka: `char id[4]`, `u32 długość` (z 8-bajtowym nagłówkiem), dane.
Plik = jedna kromka `E3D0` (długość = długość pliku), w niej:

| Kromka | Zawartość |
|---|---|
| `SUBn` | submodele, rekord `256 + 64·n` B (n = cyfra ASCII w `id[3]`) |
| `TRA0` | macierze 4×4 float (64 B), **column-major** (sprawdzone) |
| `TRA1` | to samo w double (128 B) → rzutować na float |
| `VNT0` | wierzchołek 32 B: pos f32×3, normal f32×3, uv f32×2 |
| `VNT1` | 20 B: pos half×4 (4. pomijamy), normal snorm 10-10-10-2 (u32), uv half×2, tangent snorm 10-10-10-2 |
| `VNT2` | 48 B: pos×3, normal×3, uv×2, tangent×4 (float) |
| `VNT4/5/6` | jak 0/1/2 + userdata po każdym wierzchołku: +16 B (4/6), +8 B (5) |
| `IDX1/2/4` | indeksy u8/u16/u32, **względem pierwszego wierzchołka submodelu** |
| `TEX0` | nazwy materiałów, każda zakończona `\0`; indeks 0 nieużywany, numeracja od 1 |
| `NAM0` | nazwy submodeli zakończone `\0`, numeracja od 0 |

Nieznane kromki pomijamy. Kodowanie nazw: **cp1250**. Znaki `\` w ścieżkach zamieniamy na `/`.

### 2.2 Rekord SUB (offsety w bajtach)
| Off | Typ | Pole |
|---|---|---|
| 0 | i32 | następny (rodzeństwo), -1 = brak |
| 4 | i32 | pierwsze dziecko, -1 = brak |
| 8 | i32 | typ: 0 punkty, 4 trójkąty, 256 transformacja/emiter („banan”), 257 światło kierunkowe, 258 punkty świecące („stars”), 259 wyświetlacz tekstowy |
| 12 | i32 | nazwa (indeks NAM0), -1 = brak |
| 16 | i32 | animacja: 0 brak, 4–11 zegary, 12 billboard, 13 wind, 14 sky, 15 digital, 16 digiclk, 17 ruchomy (eventy) |
| 20 | u32 | flagi: bit 4 nieprzezroczysty, bit 5 przezroczysty, bit 8 indeksowany, bit 14 animowany, bit 15 ma macierz |
| 24 | i32 | macierz (indeks TRA), -1 = jednostkowa |
| 28 | i32 | liczba wierzchołków |
| 32 | i32 | pierwszy wierzchołek (indeks absolutny w VNT) |
| 36 | i32 | materiał: ≥1 = TEX0[n], 0 = „colored”, -1…-4 = tekstura wymienna 1–4 |
| 44 | f32 | próg świecenia (selfillum) |
| 48 | f32×4 | ambient RGBA |
| 64 | f32×4 | diffuse RGBA (używany przy „colored”) |
| 80 | f32×4 | specular |
| 96 | f32×4 | emisja (używane tylko A) |
| 116 | f32 | **kwadrat** maks. odległości widoczności |
| 120 | f32 | **kwadrat** min. odległości |
| 124 | f32×8 | parametry światła (attenuacja, cos stożków; kąt > 1 to stopnie pełnego stożka) |
| 156 | i32 | liczba indeksów (0 = bez indeksów) |
| 160 | i32 | pierwszy indeks w IDX |
| 164 | f32 | mnożnik diffuse punktu świecącego |

Drzewo: korzeń to submodel 0, potem łańcuch `następny` i rekurencyjnie `dziecko`.
Macierz świata węzła = macierz świata rodzica × macierz własna.

### 2.3 Materiały i tekstury MaSzyny
Nazwa z TEX0 (np. `tabor/aircoupler`, `6d-podwozie`, `tabor/#sprzeg2`, `colored`).
Rozwiązywanie (pierwsze trafienie wygrywa; `R` = katalog główny MaSzyny, wykryty jako
rodzic `dynamic/`):
1. `<folder modelu>/<nazwa>.mat`, potem `<folder modelu>/<nazwa>.dds|.tga|.png`
2. `R/textures/<nazwa>.mat`, potem `R/textures/<nazwa>.dds|.tga|.png`
3. `R/<nazwa>` (nazwy typu `dynamic/pkp/sp42_v1/reczny`, `textures/tabor/radiotel`: spotykane w kabinach)

Plik `.mat` jest tekstowy, para `klucz: wartość` rozdzielona białymi znakami:
- tekstura główna: `texture1:` albo `texture_diffuse:`. Pozostałe klucze (normalmap, `shader:`, `texture2`) pomijamy, bo PSX;
- bloki pór roku, np. `winter: { ... }`: pomijamy, bierzemy wpisy spoza bloków (lato);
- ścieżka z `.mat` (bez rozszerzenia) może być względem folderu `.mat` (`skins/6d-099`),
  `R/` (`textures\tabor\aircoupler1`) albo `R/textures/`: próbować w tej kolejności.

Przezroczystość (ASSUMPTION, konwencja MaSzyny): `@` na początku nazwy pliku = blend, `#` = alpha test.
Pozostałe z kanałem alfa = alpha test, bez alfy = nieprzezroczyste. Flagi SUB (bit 4/5) mają pierwszeństwo, jeśli są ustawione.

**Tekstury wymienne (-1…-4)** to skórki. W SM42 skórka `6d-099` = `6d-099.mat` w folderze
pojazdu (→ `skins/6d-099.dds`). Slot 1 to skórka, slot 2–4 to rzadkie dodatki (ASSUMPTION).

### 2.4 Plik `.mmd` (opis pojazdu MaSzyny)
Translator czyta z niego tylko:
- `models: x.t3d` → model nadwozia `x.e3d` (rozszerzenie zamieniamy na `.e3d`);
- `lowpolyinterior: y.t3d` → uproszczone wnętrze (opcjonalne);
- `animwheelprefix: wheel0` → prefiks nazw kół;
- `animations: a b c d ...` → pomijamy;
- wszystkie słowa z pliku → zbiór nazw, które MaSzyna animuje (do § 4.3).

Kabina (`*_kabina.e3d`) to osobny model na później (M+).

### 2.5 Układ osi
Po przemnożeniu przez macierze (korzeń SM42 ma „banana”
`(-1,0,0 | 0,0,1 | 0,1,0)`, który przelicza osie z 3ds Max) mamy:
**Y w górę, Z wzdłuż pojazdu, X w poprzek, Y = 0 na główce szyny**, prawoskrętny układ.
To ten sam układ co w 785: pojazd w grze stoi tak, że **+Z = kierunek jazdy**
(`app.cpp`: `quatLookAt(-dir)`, „+Z -> dir”). Translator nie zamienia osi.
- Który koniec to przód: ASSUMPTION, przełącznik `--turn180`.
- Kolejność wierzchołków w trójkącie: zakładamy CCW = przód. Przy macierzy z ujemnym wyznacznikiem
  (lustro) translator odwraca trójkąt. Gdy model w grze świeci „od środka”, użyć `--flip-winding`.
- **DDS MaSzyny są zapisane do góry nogami (sprawdzone na SM42 w Blenderze).** Dla części z teksturą
  DDS: `v = 1 - v` (albo odwrócić obraz przy konwersji). TGA/PNG zostają bez zmian. Działająca
  implementacja całego odczytu E3D: `tools/blender/io_import_e3d.py` (funkcje `parse_e3d`,
  `submodel_geometry`, `resolve_texture`, bez `bpy`), translator może je zaimportować.

### 2.6 Pomiary na SM42 (`6d.e3d`, 1.34 MB)
- Kromki: `SUB0` (118 submodeli), `TRA0`, `IDX2`, `VNT2` (24 336 wierzchołków), `TEX0`, `NAM0`.
- Typy: 106 × trójkąty, 10 × światło 257, 2 × banan 256 (`baza`, `smokesource_default`).
- Animacje: 114 × 0, 4 × 17.
- Wymiary po macierzach: X −1.59…1.60, Y −0.04…4.39, Z −7.50…7.51 m (zgadza się z 14.24 m
  długości i 3.17 m szerokości w `sm42.veh`).
- Maks. odległość widoczności: 1e6 (= 1000 m), 6400 (= 80 m) dla drobiazgów, 640000 (= 800 m) dla lamp.
- Inne modele: `VNT0` bez indeksów (st44), `VNT2 + IDX2` (en57). Translator musi obsłużyć
  VNT0/1/2/4/5/6 i IDX1/2/4.

---

## 3. Format `.785m`

Little-endian. Nagłówek i sekcje jak w `.785t`:

```
magic "785M" | u32 version (=1) | u32 sectionCount | sections...
section: u32 fourcc | u32 sectionVersion | u64 size | payload
```

Loader pomija nieznane sekcje. Kolejność sekcji dowolna. Wymagane: `STRS`, `NODE`, `VERT`.

### `STRS`: tablica napisów
`u32 count`, potem `count × (u16 len, len bajtów UTF-8)`. Indeks `0xFFFFFFFF` = brak.

### `MATL`: materiały
`u32 count`, rekord 32 B:
| Pole | Typ | Opis |
|---|---|---|
| name | u32 | STRS (nazwa z E3D, do debugowania) |
| texture | u32 | STRS: ścieżka DDS **względem pliku `.785m`**, brak = kolor |
| kind | u8 | 0 stała tekstura, 1 wymienna, 2 kolor |
| slot | u8 | 1–4 dla wymiennej, inaczej 0 |
| alpha | u8 | 0 opaque, 1 alpha test (próg 0.5), 2 blend |
| flags | u8 | bit 0: dwustronny (z E3D zawsze 0) |
| color | u8×4 | RGBA8 (diffuse; mnożnik tekstury) |
| emissive | f32 | próg świecenia z E3D (selfillum), −1 = nigdy |
| reserved | u32×3 | 0 |

### `NODE`: węzły (drzewo)
`u32 count`, rekord 80 B. **Kolejność: rodzic zawsze przed dzieckiem** (DFS), więc macierze
świata liczy się jedną pętlą.
| Pole | Typ | Opis |
|---|---|---|
| name | u32 | STRS, brak = węzeł anonimowy |
| parent | i32 | indeks węzła, −1 = korzeń |
| kind | u16 | 0 grupa, 1 siatka, 2 światło, 3 punkty świecące, 4 emiter dymu |
| anim | u16 | rodzaj animacji z E3D (0–17), bez zmian |
| flags | u32 | bit 0: węzeł domyślnie ukryty (np. `*_on`); bit 1: koło (prefiks kół) |
| local | f32×12 | macierz lokalna 3×4, kolumnami (oś X, Y, Z, przesunięcie) |
| minDist | f32 | metry (pierwiastek z E3D), 0 = brak |
| maxDist | f32 | metry, 0 = bez limitu |
| firstPart | u32 | indeks w `PART` |
| partCount | u32 | |

### `PART`: kawałki geometrii (jeden draw call)
`u32 count`, rekord 24 B: `u32 node, u32 material, u32 firstVertex, u32 vertexCount,
u32 firstIndex, u32 indexCount`. Indeksy są względem `firstVertex`, jak w E3D.
Geometria części jest w **układzie swojego węzła**.

### `VERT`: wierzchołki
`u32 count`, potem `count × 20 B`: `f32 pos[3]`, `u32 normal` (snorm 10:10:10:2, w = 0),
`f16 uv[2]`. To dokładnie format upload z `Renderer::createMesh`.

### `INDX`: indeksy
`u32 count`, `u32 indices[count]` (prosto; u16 w razie potrzeby jako sekcja v2).

### `LITE`: światła (opcjonalnie)
`u32 count`, rekord 32 B: `u32 node, u8 rgba[4], f32 cosHotspot, f32 cosFalloff,
f32 nearAttenEnd, f32 farRadius, f32 intensity, u32 reserved`. Dla „stars” (258) jeden rekord na punkt,
pozycja w `node` (dla każdego punktu translator tworzy węzeł z przesunięciem).

### `BNDS`: obrys
`f32 min[3], f32 max[3]` w układzie modelu (po wszystkich macierzach), do cullingu.

---

## 4. Translator `tools/e3d_convert.py`

Python: standardowa biblioteka, Pillow do odczytu DDS/TGA (Pillow jest już używany w
`tools/psx_textures.py`) i `texcook` z repo do DDS BC. Uruchamiać `python -I`. Pliki MaSzyny to
obce dane, więc ścieżki podajemy jako argumenty.

```
python -I tools/e3d_convert.py I:/MaSZyna/dynamic/pkp/sm42_v1/6d.mmd \
    --out assets/mods/vehicles/sm42/model --texcook build/windows/bin/RelWithDebInfo/texcook.exe \
    [--model 6d.e3d] [--skins all|6d-099,6d-1076] [--max-tex 128] [--turn180] [--flip-v] [--flip-winding] [--keep-all]
```
Wejście: `.mmd` (z niego model i wnętrze) albo pojedynczy `.e3d`.

### 4.1 Wyjście
```
assets/mods/vehicles/sm42/model/
  6d.785m                  nadwozie
  6d_interior.785m         z lowpolyinterior (jeśli jest)
  tex/<nazwa>.dds          tekstury stałe (nazwa spłaszczona: tabor/#sprzeg2 -> tabor_#sprzeg2)
  skins/<skórka>.dds       skórki dla slotu 1 (i <skórka>_2.dds itd. dla innych slotów)
  model.txt                raport: węzły, części, materiały, brakujące tekstury, ostrzeżenia
```

### 4.2 Kroki
1. **Kromki.** Sprawdź `E3D0`, zbierz podkromki. Brak `SUB` → błąd. VNT/IDX dekoduj według id.
   Half: `struct` format `e`. Snorm 10-10-10-2: `x = sext10(v & 1023) / 511` itd., obcięte do [−1, 1].
2. **Drzewo.** Przejdź od submodelu 0 (`następny`/`dziecko`), z ochroną przed cyklem (zbiór
   odwiedzonych). Policz macierz świata każdego węzła.
3. **Wybór węzłów, które zostają** (reszta jest „pieczona”, § 4.3).
4. **Geometria.** Dla każdego submodelu typu 4: weź wierzchołki `[first, first+count)` i indeksy
   (albo bez indeksów: 0..n−1). Przelicz do układu **zachowanego przodka**
   (`inverse(świat_przodka) × świat_submodelu`). Normalne: macierzą odwrotną-transponowaną + normalizacja.
   Ujemny wyznacznik → odwróć kolejność w trójkątach. Złącz części tego samego węzła i materiału.
   Typ 0 (punkty) i 259 (tekst) pomiń i zapisz w raporcie.
5. **Typ 256:** węzeł grupy; nazwa `smokesource*` → `kind = 4`. **257:** `kind = 2` + rekord `LITE`.
   **258:** punkty z pozycji wierzchołków, kolor z „normalnej” → `LITE`.
6. **LOD:** `maxDist = sqrt(f116)` (wartość ≥ 1e6 → 0, bez limitu), `minDist = sqrt(f120)`.
   Gdy pieczemy dziecko o innym `maxDist` niż przodek, zostaje ono osobnym węzłem (bez ruchu),
   żeby drobiazgi dalej znikały z odległością.
7. **Materiały** (§ 2.3). „colored” → `kind 2`, kolor z diffuse submodelu. Wymienne → `kind 1`.
   Kolor dla tekstur = biały.
8. **Tekstury:** odczyt Pillow (DDS DXT1/3/5, TGA), opcjonalnie `--flip-v`, zmniejszenie do
   `--max-tex` (domyślnie 128, styl PSX; pojazdy gracza mogą mieć 256: decyzja właściciela, wpisać do
   DECISIONS), PNG do katalogu tymczasowego, potem `texcook` (BC1 bez alfy, BC3 z alfą).
   Brak pliku → materiał koloru szarego + ostrzeżenie w raporcie, bez przerywania.
9. **Skórki:** `--skins all` = każdy `*.mat` w folderze pojazdu, którego nazwy nie ma w TEX0 i
   który wskazuje istniejący plik. Wynik `skins/<nazwa_mat>.dds`.
10. **Zapis** `.785m` (§ 3) i `model.txt`.

### 4.3 Które węzły zostają (reszta się piecze w rodzica)
Węzeł zostaje, jeśli:
- `anim != 0`, albo
- jego nazwa występuje w `.mmd` (zbiór słów z § 2.4), albo
- nazwa zaczyna się od `animwheelprefix` (→ flaga koła), albo
- nazwa kończy się na `_on` / `_off` (bez względu na wielkość liter; `_on` → domyślnie ukryty), albo
- typ 257/258/256-emiter, albo
- ma inne LOD niż przodek (§ 4.2 p. 6).

Korzeń zostaje zawsze. `--keep-all` zachowuje wszystko (debug).
Cel: SM42 ze 106 siatek ma spaść do kilkunastu części. Budżet: ≤ 32 draw calle na pojazd z zewnątrz
(ASSUMPTION, GTX 960).

### 4.4 Testy narzędzia
`tests/test_e3d_convert.py` (unittest, jak testy `station_gen`): mały syntetyczny E3D zbudowany w
teście (2 submodele, macierz, VNT0 i VNT2 + IDX2, `TEX0` z „colored”) → sprawdzić drzewo, pieczenie
macierzy, odwrócenie przy ujemnym wyznaczniku, sqrt LOD i bajty `.785m`.

---

## 5. Silnik: kolejność wdrożenia

Każdy krok kończy się buildem bez ostrzeżeń i testem (zasady skilla `tengine`).

**Krok 1: loader (moduł `assets`).**
`engine/assets/include/te/assets/model785.hpp` + `src/model785.cpp`:
```cpp
struct Model785Node { std::string name; i32 parent; u16 kind, anim; u32 flags;
                      glm::mat4 local; float minDist, maxDist; u32 firstPart, partCount; };
struct Model785Part { u32 node, material; MeshData mesh; };   // na start rozpakowane do MeshVertex
struct Model785Data { std::vector<MaterialData> materials; /* + kind, slot, alpha */
                      std::vector<Model785Node> nodes; std::vector<Model785Part> parts;
                      glm::vec3 boundsMin, boundsMax; };
[[nodiscard]] Result<Model785Data> loadModel785(const std::filesystem::path& path);
```
Czytanie przez `te/core/binary_io.hpp`. Walidacja: rodzic < indeks, zakresy części w
VERT/INDX, indeksy < vertexCount → błąd `Result`, nie assert (dane z modów).
Test doctest w `tests/`: zakodować mały model w teście, odczytać i porównać.
Na start części rozpakowujemy do `MeshVertex` (32 B), żeby użyć `Renderer::createMesh`.
Upload spakowanych 20 B bez przeliczania to późniejsza optymalizacja.

**Krok 2: renderer, model statyczny.**
`Renderer::loadModel785(path)` → `Model` (istniejąca struktura: lista `MeshHandle`). Każdą część
przemnożyć przez macierz świata węzła (jak glTF) i scalić według materiału. Tekstury DDS jak w
`loadModel` (cache po ścieżce). Materiał `kind 1` na razie bierze pierwszą skórkę. Alpha test i blend:
sprawdzić, co obsługuje `MaterialDesc`. Jeśli nic, dopisać do M+, a na razie opaque.

**Krok 3: pojazd w grze.**
- `.veh`: nowe klucze `model = model/6d.785m` (względem pliku `.veh`) i `skin = 6d-099`.
  `vehicle_io` odrzuca nieznane klucze, więc trzeba je dodać do parsera i `VehicleDef`
  (w `dyn` tylko jako napisy; symulacja nie ładuje modelu).
- `game/src/app.cpp` (~l. 760, rysowanie klocka): gdy pojazd ma model, rysować `drawModel`
  z `position = środek pojazdu na torze na wysokości główki szyny` (Y modelu 0 = szyna),
  `rotation` jak klocek, `scale = 1`. Bez modelu zostaje klocek.
- Modele ładować raz na plik (mapa ścieżka → `Model`), nie na pojazd.
- Test: `bar game --station bedzin` z SM42, zrzut ekranu (`references/build.md`).

**Krok 4: hierarchia i animacje.**
- `render::NodeModel`: części przypięte do węzłów + `drawNodeModel(model, instance, span<const glm::mat4> nodeWorld)`.
  Macierze świata liczone w `game/` (bez alokacji w klatce: bufor w obiekcie pojazdu).
- Koła (flaga bit 1): obrót wokół lokalnej osi X o `drogę / promień`. Promień z obrysu części koła
  (połowa wysokości) albo z `.veh` (`wheel_diameter_mm`, jeśli dodamy).
- `*_on` / `*_off`: widoczność z ich stanu w symulacji (światła czołowe). Na razie `_off` widoczne.
- `minDist` / `maxDist`: pomijanie węzła i jego dzieci według odległości od kamery.
- Wózki (obrót w łuku), pantografy, drzwi: osobny etap, dopisać do ROADMAP/M+.

**Krok 5 (później, M+):** światła `LITE`, dym, kabina `*_kabina.e3d` z klikanymi elementami,
upload spakowanych wierzchołków, wnętrze low-poly.

---

## 6. Ryzyka i rzeczy do rozstrzygnięcia na SM42
- Przód modelu (`--turn180`), odwrócenie V w DDS (`--flip-v`), kolejność wierzchołków: sprawdzić na
  zrzucie ekranu i wpisać domyślne wartości do `docs/DECISIONS.md`.
- Liczba trójkątów: SM42 ma około 24 tys. wierzchołków. To dużo jak na PSX, ale mieści się w budżecie.
  Decimacja to osobny temat (M+).
- Rozmiar tekstur 128 vs 256 dla pojazdów: decyzja właściciela.
- Licencja modeli MaSzyny przy publikacji modów.

---

## 7. Pliki pojazdu MaSzyny: `.mat`, `.mmd`, `.fiz`

Folder pojazdu (np. `dynamic/pkp/sm42_v1/`) to nie tylko `.e3d`. Role plików:

| Plik | Co opisuje | Kto u nas czyta |
|---|---|---|
| `.e3d` / `.t3d` | geometria (binarna / tekstowa) | dodatek Blendera, translator |
| `.mat` | materiał: jakie tekstury nałożyć | dodatek Blendera, translator |
| `.mmd` | jak złożyć pojazd: modele, animacje, kabina, dźwięki | translator (część), później kabina/dźwięk |
| `.fiz` | fizyka: masa, wymiary, koła, hamulce, silnik | narzędzie `.fiz → .veh` (do zrobienia) |
| `.inc` | wspólne kawałki wstawiane przez `include` | wszystkie powyższe |
| `skins/`, `normals/` | DDS skórek i normalmap | przez `.mat` |

Wszystkie są tekstowe, kodowanie cp1250, komentarze `//`. Ścieżki bez rozszerzenia,
z `\` albo `/`.

### 7.1 `.mat`: materiał
Mały plik `klucz: wartość`. Każdy numer lokomotywy ma własny (`6d-099.mat`, `6d-1076.mat` …):
```
texture1: skins/6d-1076
texture2: normals/6d-1076_normal
```
| Klucz | Znaczenie |
|---|---|
| `texture1:` / `texture_diffuse:` | tekstura koloru |
| `texture2:` / `texture_normalmap:` | normalmapa |
| `shader:` | shader MaSzyny (np. `normalmap`), pomijamy |
| `param_specular:` itp. | parametry shadera, pomijamy (PSX) |
| `winter: { ... }` (też `spring/summer/autumn`) | wariant na porę roku; bierzemy wpisy spoza bloków |
| `opacity:` | faza przezroczystości (jeśli jest); zob. § 2.3 |

Ścieżka w `.mat` może być względem folderu `.mat`, katalogu MaSzyny albo `textures/` (§ 2.3).
Normalmapy MaSzyny to DDS (DXT5); w części map tylko kanały R i G mają sens (B stałe ≈ 0.5, w A maska
połysku), więc Z trzeba odtworzyć: `z = sqrt(max(0, 1 − x² − y²))`, gdzie `x = 2R − 1` i `y = 2G − 1`.
DDS normalmap też są zapisane do góry nogami, jak tekstury koloru.

**Lista skórek** = pliki `.mat` w folderze pojazdu, których nazwy nie ma w `TEX0` modelu (to nie są
materiały stałe). Numer do wyświetlania to nazwa bez prefiksu modelu: `6d-1076` → `1076`
(`list_skins`, `skin_label` w `tools/blender/io_import_e3d.py`).

### 7.2 `.mmd`: złożenie pojazdu
Sekcje `nazwa:` … `endnazwa` (wielkość liter bez znaczenia). Przykład `6d.mmd`:
```
models: 6d.t3d                       główny model (gra bierze 6d.e3d, jeśli jest)
animations: 4 0 0 4 2 0 -1           liczby animowanych elementów (koła, wózki, pantografy, ...)
lowpolyinterior: 6d_interior.t3d     uproszczone wnętrze widoczne z zewnątrz
animwheelprefix: wheel0              submodele "wheel0..." = koła do kręcenia
attachments: { components/(p3) }     doczepiane części
endmodels

locations:
 tractionmotors: -3.736 3.788 end    pozycje silników wzdłuż pojazdu [m]
 bogies: -3.736 3.788 end            pozycje czopów wózków [m]
endlocations

sounds:  ... endsounds               dźwięki zewnętrzne (silnik po obrotach, łuki, pompa)
```
Część kabinowa (w tym samym pliku albo w `.mmd.inc`):
```
cab1model: 6d_kabina.t3d             model kabiny 1 (cab2 = druga strona, cab0 = brak)
driver1pos: ...  driver1sitpos: ...  pozycja maszynisty stojąc / siedząc
brakectrl: { zasadniczy rot -0.072 0 0.1  sound0: ... }
dirkey:    { kier rot -0.09 0.01 0.1 ... }
fuse_bt:   { tylczerwprawy01 rot -0.2 0 0.1 soundinc: ... sounddec: ... }
compressor: cyl02 rot 0.4576 0 0.1   wskaźnik/manometr
```
Wpis kontrolki: `<funkcja>: <submodel kabiny> <rot|mov> <krok> <offset> <prędkość>`.
`rot` = obrót (krok na pozycję), `mov` = przesunięcie. `sound…` to dźwięki przełączania.
To gotowa mapa „która część modelu kabiny to który przełącznik” do klikania w 3D (później).

Co bierze translator już teraz: `models`, `lowpolyinterior`, `animwheelprefix`, `locations: bogies`
(pozycje wózków do ich obrotu w łuku). Reszta (kabina, dźwięki) to M+.

### 7.3 `.fiz`: fizyka
Linie `Sekcja: klucz=wartość ...` (część sekcji z kropką zamiast dwukropka: `Param.`, `Cntrl.`),
potem tabele zakończone `END-...`. Parametry `(p1)`, `(p2)` podstawia `include`:
```
include 6d.fiz.inc  74000 // M   4.0 // MaxBP   end     -> (p1)=74000, (p2)=4.0
```
Najważniejsze dla nas (SM42, `6d.fiz.inc`):
| Sekcja / klucz | Znaczenie | Jednostka | → `.veh` |
|---|---|---|---|
| `Param. M` | masa | kg | `mass_t` (/1000) |
| `Param. Vmax` | prędkość maks. | km/h | `max_speed_kmh` |
| `Param. PWR` | moc | kW | `max_power_kw` (ASSUMPTION: moc silnika, nie na obwodzie) |
| `Param. SandCap` | zapas piasku | kg | (`sander = 1` gdy > 0) |
| `Dimensions: L W H` | długość, szerokość, wysokość | m | `length_m`, `width_m`, `height_m` |
| `Dimensions: Cx` | opór aerodynamiczny | – | `drag_area_m2` ≈ Cx·W·H (ASSUMPTION) |
| `Wheels: D` | średnica koła | m | (nowy klucz, do obrotu kół) |
| `Wheels: Tw` | rozstaw | m | `gauge_m` |
| `Wheels: Axle` | układ osi (`Bo'Bo'`) | – | `axles`, `rigid_frame` |
| `Wheels: Bd` | rozstaw czopów wózków | m | `axle_base_m` |
| `Wheels: Rmin` | min. promień łuku | m | – |
| `Brake: MBF`, `MaxBP`, `BCN`, `BCR`, `BCD` | siła hamowania, max ciśnienie w cylindrze, liczba / średnica cylindrów | kN, bar, – , m | `max_brake_force_kn`, `air.max_cylinder_bar` |
| `Brake: BrakeValve` | rozrząd (`LSt`, `ESt3`…) | – | `air.distributor` |
| `Cntrl. BrakeHandle`, `LocBrakeHandle` | zawór maszynisty (`FV4a`) / pomocniczy | – | `air.driver_valve` |
| `Cntrl. MCPN` | liczba pozycji nastawnika | – | `notches` |
| `Engine: Ftmax` | maks. siła pociągowa | N | `max_tractive_force_kn` (/1000) |
| `Engine: EngineType` | typ napędu (`DumbDE`, `ElectricSeriesMotor`…) | – | – |
| `BuffCoupl.` | zderzaki i sprzęg (sztywności, siły) | N/m, N | później (sprzęganie) |
| `WWList`, `MotorParamTable` | charakterystyki silnika na pozycjach | tabela | później |

Pierwsze dane do `.veh` można więc wyciągnąć automatycznie (narzędzie `tools/fiz_to_veh.py`, do
zrobienia; do `docs/roadmap/M+.md`). Wartości trzeba porównać z naszymi źródłami (skill `tabor`),
bo `.fiz` to dane gry, nie dokumentacja. Rozbieżności oznaczać `ASSUMPTION`.
