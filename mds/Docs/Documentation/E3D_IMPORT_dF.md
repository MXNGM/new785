# Import pojazdów MaSzyny → 785

Cel: narzędzie `tools/maszyna_import.py` zamienia folder pojazdu MaSzyny (np.
`I:/MaSZyna/dynamic/pkp/sm42_v1`) na mod 785 w `assets/mods/vehicles/<id>/`, a gra go ładuje.
`I:/MaSZyna` jest **tylko do odczytu**. Działający odczyt E3D, `.mat` i skórek jest już w
`tools/blender/io_import_e3d.py` (`parse_e3d`, `submodel_geometry`, `resolve_material`, `list_skins`,
`skin_label`, czysty Python bez `bpy`): importuj go, nie pisz od nowa. Pliki MaSzyny są tekstowe w cp1250,
`//` to komentarz, ścieżki są bez rozszerzenia (`\` lub `/`). `R` = katalog główny MaSzyny.
Licencja modeli MaSzyny: sprawdzić przed publikacją moda.

## 1. Co jest w folderze MaSzyny i dokąd trafia

| MaSzyna | Zawiera | 785 |
|---|---|---|
| `*.e3d` | geometria, hierarchia, animacje, światła, LOD | `model/*.785m` (§ 3) |
| `*.mat`, `skins/`, `normals/`, `R/textures/` | tekstury, skórki, normalmapy | `tex/*.dds`, `skins/<nr>.dds` (+`_n.dds`) |
| `*.mmd` | które modele, koła, wózki, kabina, dźwięki | klucze `.veh`, `cab.txt`, `sounds.txt` |
| `*.fiz` (+`.inc`) | fizyka | klucze `.veh` |
| `R/sounds/*.ogg` | dźwięki (w `.mmd` jako `.wav`, na dysku `.ogg`) | `sounds/*.ogg` |

## 2. Format E3D (krótko)

Little-endian. Kromka = `char id[4]`, `u32 len` (z nagłówkiem), dane. Plik = `E3D0` z podkromkami:
`SUBn` (submodele, rekord `256+64·n` B), `TRA0` (macierze 4×4 float, **column-major**), `TRA1` (double),
`VNT0` (32 B: pos3 nrm3 uv2 float), `VNT1` (20 B: pos half×4, nrm snorm 10-10-10-2, uv half×2, tangent),
`VNT2` (48 B: float pos3 nrm3 uv2 tan4), `VNT4/5/6` (jak 0/1/2 + 16/8/16 B userdata),
`IDX1/2/4` (indeksy, **względem pierwszego wierzchołka submodelu**), `TEX0` (nazwy materiałów, `\0`, od 1),
`NAM0` (nazwy submodeli, od 0). Nieznane pomijać. Indeksy liczyć tylko, gdy jest kromka IDX
(w modelach VNT0 pole liczby indeksów zawiera śmieci).

Rekord SUB: `0 next`, `4 child`, `8 type`, `12 name`, `16 anim`, `20 flags`, `24 matrix (-1 = I)`,
`28 nVert`, `32 firstVert`, `36 material (>0 TEX0, 0 kolor, -1..-4 skórka)`, `44 selfillum`,
`64 diffuse rgba`, `116/120 max/min dystans²`, `124 parametry światła ×8`, `156 nIdx`, `160 firstIdx`.
Drzewo zaczyna się od submodelu 0, łańcuch `next` + `child`, macierz świata = rodzic × własna.

Typy: `4` trójkąty, `256` grupa („banan”) / emiter dymu (`smokesource*`), `257` światło kierunkowe,
`258` punkty świecące (kolor w normalnej), `0` punkty, `259` tekst (pomijamy).
Animacje (`anim`): `0` brak, `4–11` zegary (sek./min./godz.), `12` billboard, `13` wiatr, `14` niebo,
`15` licznik, `16` zegar cyfrowy, `17` ruchomy sterowany przez symulację.

**Osie:** po macierzach (korzeń SM42 ma macierz T3D→scena) jest Y w górę, Z wzdłuż pojazdu, Y=0 na
główce szyny, układ prawoskrętny. W grze `+Z` = kierunek jazdy, więc osi się nie zamienia. Przód modelu:
sprawdzić na zrzucie (`--turn180`). SM42: 118 submodeli, 24 tys. wierzchołków, 15 m wzdłuż Z.

## 3. Tekstury, skórki, normalmapy

- Nazwa z TEX0 → pierwsze trafienie: `<folder>/<n>.mat`, `<folder>/<n>.dds|tga|png`, to samo w
  `R/textures/`, potem `R/<n>`. `colored` = bez tekstury, kolor z `diffuse`.
- `.mat`: `texture1:` / `texture_diffuse:` = kolor, `texture2:` / `texture_normalmap:` = normalmapa.
  Bloki `winter: { }` itd. pomijamy. Ścieżka względem folderu `.mat`, potem `R/`, potem `R/textures/`.
- **DDS MaSzyny są do góry nogami**: przy konwersji odwrócić obraz w pionie (sprawdzone na SM42).
- Przezroczystość: nazwa zaczyna się od `@` → blend, od `#` → alpha test (ASSUMPTION). Flagi SUB:
  bit 4 opaque, bit 5 przezroczysty.
- **Skórki** (materiał −1…−4): pliki `.mat` w folderze pojazdu, których nie ma w TEX0. Numer =
  nazwa bez prefiksu modelu (`6d-1076` → `1076`). Każda skórka ma własną normalmapę w swoim `.mat`.
- **Normalmapy** (DXT5): sens mają tylko R i G, a Z trzeba odtworzyć: `z = sqrt(1−x²−y²)`, gdzie
  `x = 2R−1` i `y = 2G−1`. A zawiera maskę połysku.
  Konwertować do BC5 (RG) albo zapisać XY i odtwarzać Z w shaderze.
- Wszystko przez `tools/texcook` (PNG → DDS BC1/BC3/BC5), maks. 128 px (PSX; 256 dla pojazdów to
  decyzja właściciela). Odczyt DDS/TGA: Pillow.

## 4. Animacje i ruchome części

Źródła: `anim` w E3D, `.mmd` (`animwheelprefix`, `locations`, kontrolki kabiny).
- **Koła**: submodele z prefiksem `animwheelprefix` (np. `wheel0`) obracamy wokół lokalnej osi X
  o `droga / (D/2)` (`D` z `.fiz Wheels:`).
- **Wózki**: `locations: bogies: z1 z2` (m wzdłuż pojazdu), skręt w łuku według toru.
- **Lampy**: submodele `*_on` / `*_off`, ich widoczność zależy od stanu świateł w symulacji.
- **Zegary, wiatr, billboard** (`anim 4–16`): czas / kamera, bez symulacji.
- **Kabina** (`.mmd`, cz. kabinowa): `cab1model:` / `cab2model:` (model kabiny), `driver1pos:`,
  `driver1sitpos:` (pozycja maszynisty), kontrolki
  `<funkcja>: { <submodel> <rot|mov> <krok> <offset> <prędkość> soundinc: .. sounddec: .. sound<n>: .. }`
  lub w skrócie `<funkcja>: <submodel> rot <krok> <offset> <prędkość>` (wskaźniki, np. `compressor: cyl02 rot ...`).
  `rot` = obrót o `krok` na pozycję, `mov` = przesunięcie. To gotowa mapa „submodel → przełącznik” do
  klikania w 3D. Nazwy funkcji (`brakectrl`, `dirkey`, `fuse_bt`, …) mapujemy na nasze komendy.
- **LOD**: `maxDist = sqrt(f116)` (≥ 1000 m = brak limitu), `minDist = sqrt(f120)`.

## 5. Dźwięk (`.mmd sounds:`)

Pliki w `R/sounds/`. W `.mmd` są zapisane jako `.wav`, a na dysku leżą jako `.ogg` (szukać obu).
Nazwy zawierają `[1007]`, `!` i podobne znaki; to część nazwy pliku.
Formy wpisu:
- `name: plik.wav [amplituda offset]`: dźwięk pojedynczy;
- `name: { soundbegin: a soundmain: b soundend: c  amplitudefactor: f amplitudeoffset: o range: r
  placement: internal|external offset: [x, y, z] }`;
- `soundmain: [ a b c ]`: losowy wybór z listy;
- `engine: { sound495: a pitch495: 495 sound600: b ... crossfade: 90 }`: próbki według obrotów (RPM)
  z przenikaniem. Tak samo `curve: { sound20: .. }` według prędkości;
- `include stukot.inc end`: wstawka z pliku `.inc`.
W 785: kopiujemy `.ogg` do `sounds/` i zapisujemy `sounds.txt` (`<funkcja> <plik> [param=wartość...]`,
listy RPM/prędkości jako pary). Odtwarzanie będzie po dodaniu miniaudio (zależność do zatwierdzenia, M+).

## 6. Fizyka (`.fiz` → `.veh`)

Linie `Sekcja: klucz=wartość ...` (też `Param.`, `Cntrl.`), tabele kończą się `END-...`.
`include x.fiz.inc  74000 // M  4.0 // MaxBP  end` podstawia `(p1)`, `(p2)`.
| `.fiz` | `.veh` |
|---|---|
| `Param. M` [kg], `Vmax`, `PWR` [kW] | `mass_t`, `max_speed_kmh`, `max_power_kw` |
| `Dimensions: L W H Cx` | `length_m`, `width_m`, `height_m`, `drag_area_m2 ≈ Cx·W·H` |
| `Wheels: D Tw Axle Bd` | (nowy `wheel_diameter_m`), `gauge_m`, `axles`/`rigid_frame` z `Bo'Bo'`, `axle_base_m` |
| `Brake: MBF MaxBP BrakeValve` | `max_brake_force_kn`, `air.max_cylinder_bar`, `air.distributor` |
| `Cntrl. BrakeHandle MCPN` | `air.driver_valve`, `notches` |
| `Engine: Ftmax` [N] | `max_tractive_force_kn` |
| `BuffCoupl.`, `WWList`, `MotorParamTable` | później (sprzęgi, charakterystyki) |
`.fiz` to dane z gry, nie dokumentacja: sprawdzić skillem `tabor`, a rozbieżności oznaczyć `ASSUMPTION`.

## 7. Nasz format

### 7.1 Mod pojazdu
```
assets/mods/vehicles/sm42/
  sm42.veh          fizyka + klucze: model = model/6d.785m, cab = model/6d_kabina.785m,
                    wheel_prefix = wheel0, bogies_m = -3.736 3.788, skin = 1076
  model/*.785m      nadwozie, wnętrze low-poly, kabina
  tex/*.dds         tekstury stałe        skins/<nr>.dds, skins/<nr>_n.dds
  cab.txt           kontrolki kabiny (§ 4)  sounds.txt + sounds/*.ogg (§ 5)
  import.txt        raport: brakujące pliki, ostrzeżenia
```
`vehicle_io` odrzuca nieznane klucze, więc nowe trzeba dopisać do parsera i `VehicleDef`
(w `dyn` tylko jako napisy).

### 7.2 `.785m` (binarny, jak `.785t`)
`"785M" | u32 version=1 | u32 sectionCount | sekcje: u32 fourcc | u32 ver | u64 size | dane`.
Nieznane sekcje loader pomija.
- `STRS`: `u32 n`, `n × (u16 len, utf8)`; brak = `0xFFFFFFFF`.
- `MATL`: `u32 n`, po 32 B: `u32 name, u32 tex, u32 normalTex, u8 kind (0 stała, 1 skórka, 2 kolor),
  u8 slot, u8 alpha (0 opaque, 1 test, 2 blend), u8 flags, u8 rgba[4], f32 selfillum, u32 pad[2]`.
- `NODE`: `u32 n`, po 80 B, **rodzic przed dzieckiem**: `u32 name, i32 parent, u16 kind (0 grupa,
  1 siatka, 2 światło, 3 punkty, 4 emiter), u16 anim (E3D 0–17), u32 flags (b0 ukryty domyślnie / _on,
  b1 koło), f32 local[12] (3×4 kolumnami), f32 minDist, f32 maxDist, u32 firstPart, u32 partCount`.
- `PART`: `u32 n`, po 24 B: `u32 node, material, firstVertex, vertexCount, firstIndex, indexCount`.
  Geometria jest w układzie węzła.
- `VERT`: `u32 n`, po 20 B: `f32 pos[3], u32 normal snorm 10:10:10:2, f16 uv[2]`, czyli format GPU.
- `INDX`: `u32 n`, `u32[n]`.
- `LITE`: `u32 n`, po 32 B: `u32 node, u8 rgba[4], f32 cosHotspot, cosFalloff, nearAttenEnd,
  farRadius, intensity, u32 pad`.
- `BNDS`: `f32 min[3], max[3]`.

Translator **piecze** nieruchome submodele w najbliższego zachowanego przodka i scala je według
materiału. Węzeł zostaje, gdy: `anim≠0`, jego nazwa jest w `.mmd`, zaczyna się od prefiksu kół,
kończy się `_on` / `_off`, ma typ 256-emiter / 257 / 258 albo inny LOD niż rodzic.
Przy pieczeniu: normalne liczyć macierzą odwrotną-transponowaną, a przy ujemnym wyznaczniku odwrócić
trójkąty. Cel: ≤ 32 draw calle na pojazd (GTX 960).

## 8. Kolejność wdrożenia (każdy krok: build bez ostrzeżeń + test)

1. `tools/maszyna_import.py` + `tests/test_maszyna_import.py` (syntetyczny E3D → `.785m`, sprawdzić
   bajty, pieczenie, LOD, flip DDS). Wejście: `.mmd`. Opcje: `--skins all|lista`, `--max-tex`, `--turn180`.
2. `te::assets::loadModel785` (`engine/assets`) + test doctest; dane z modów walidować przez `Result`.
3. `Renderer`: model statyczny (węzły przemnożone, scalone według materiału), skórka = tekstura slotu 1.
4. `.veh`: klucze modelu; w `app.cpp` pojazd z modelem rysowany zamiast klocka (`scale 1`, Y=0 = szyna).
   Test: `785.exe --station bedzin` z SM42 + zrzut ekranu.
5. Hierarchia: koła, wózki, `_on` / `_off`, LOD (macierze w buforze pojazdu, zero alokacji w klatce).
6. M+: normalmapy w shaderze, światła, dym, kabina + `cab.txt`, dźwięk (`sounds.txt`, miniaudio),
   `.fiz → .veh`.

## 6. Kabina generyczna i dźwięki pojazdu (S3.6)

- **Kontrolki kabiny:** wszystkie klucze `.mmd` z `rot`/`mov` albo `i-*` bez wbudowanego znaczenia lądują w `Model785::cabControls` (`.785m` v7, max 64). Rodzaj z nazwy klucza (przycisk, przełącznik, lampka, wskaźnik, dźwignia, selektor 1..10, pokrętło 0..1), szczegóły: `Documentation/formats/785m.md`, `Program/modules/assets-import/how_dF.md`.
- **Kąt obrotu** w MaSzynie: `(offset + skala x wartość) x 360` stopni (`vehicle/Gauge.cpp`), a wartość to natywna pozycja (nastawnik: pozycja, hamulec pomocniczy: 0..10, kanał radia: 1..10, głośność: 0..1). Dlatego importer mnoży skalę `localbrake` przez 10.
- **Dźwięki spoza `.mmd` sound-kluczy:** `radiocall3` (`24150_koliber_zew3`) dokłada importer, gdy jest `radiocall3_sw`. `localbrakesound` zapisane jako `soundset` nie jest czytane (dopisać do `sounds.txt` ręcznie).
- **Źródło prawdy o znaczeniu dźwięków i kontrolek:** repozytorium `MaSzyna-EU07/maszyna` (`vehicle/Train.cpp`, `vehicle/DynObj.cpp`, `McZapkie/hamulce.cpp`, `vehicle/Gauge.cpp`); czytać tam, zamiast zgadywać.
