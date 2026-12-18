# task.md: bieżące zlecenie Modelarza

Status: **zlecone 2026-12-18 (etap 2: zestawy modułowe pod automatyczne budynki)**. Styl **PS2 / GTA San Andreas** (decyzja właściciela, `guide_aF.md` sekcja 5): tekstury 256-512 px, filtr liniowy + mipmapy, malowany detal, prawdziwa geometria detali, normalne gładkie na walcach. Pierwszy zestaw (`ps2_industry`, 6 modeli + 2 kolory kontenera) jest zrobiony i zaakceptowany jako test. Nazwy `c_<nazwa>` i wpis w `claudeAssets.md` dla każdego nowego assetu (jak dotąd).

## Po co
Generator stacji z OSM (S1.2) ma sam rozpoznawać budynki i obiekty i stawiać je w odpowiednim stylu. Budynki mają dowolny obrys, więc nie da się podstawić jednego modelu: generator buduje ściany i dach z obrysu, a Ty dajesz **zestawy tekstur i części modułowych**. Obiekty punktowe (komin, silos...) to gotowe modele skalowane wysokością i średnicą.

## A. Elewacje (tekstury modułowe), paczka `ps2_buildings`, typ `tiling_texture`
Klasy (11): `tenement` (kamienica), `block` (blok z wielkiej płyty), `house` (dom jednorodzinny), `office`, `shop`, `school`, `church`, `industrial` (hala/fabryka, blacha i cegła), `warehouse`, `garage`, `barn` (stodoła/szopa).
- Dla każdej klasy plik `facade_<klasa>.png` + `.dds` (BC1/BC3 przez `texcook`) oraz opis w `facades.txt` (kolumny: klasa, plik, liczba kolumn wariantów, liczba wierszy, szerokość i wysokość komórki w metrach).
- **Siatka:** komórka = 4 m szerokości x 3 m wysokości (jedna kondygnacja), tekstura 256 x 192 px na komórkę (64 px/m, ASSUMPTION). Wiersz 0 = parter (drzwi, witryny, bramy zależnie od klasy), wiersz 1 = piętro (okna), wiersz 2 = ściana bez otworów (boki, szczyty). Kolumny = 3-4 warianty (okno pojedyncze, podwójne, balkon, ściana pusta), kafle muszą się łączyć poziomo bez szwu.
- **Kolor neutralny/jasny** (nie wypalaj mocnego odcienia), żeby generator mógł barwić wg `building:colour`; detal (cegła, tynk, brud, zacieki, parapety, szyby z odbiciem) malowany.
- Jeden wspólny atlas lub osobna tekstura na klasę: wybierz to, co mieści się w 1,5 GB VRAM całej gry (cały zestaw w BC1 poniżej ok. 8 MB).

## B. Dachy
- Tekstury `roof_<typ>.png/.dds` (256x256, powtarzalne, 4x4 m): `tiles_red`, `tiles_dark`, `flat_tar`, `corrugated_metal`, `shingle` (gonty).
- Geometria dachów liczy generator (płaski, dwuspadowy, czterospadowy, pulpitowy, pilasty); Ty dajesz **elementy dodatkowe jako małe modele**: `c_chimney_small` (komin domu, 0,5x0,5x1,2 m), `c_roof_vent` (wywietrznik), `c_dormer` (lukarna), `c_skylight` (świetlik hali), `c_ac_unit` (klimatyzator), `c_antenna` (antena TV).

## C. Obiekty punktowe (gotowe modele, skalowane przez generator)
Każdy z podziałem na części jako osobne obiekty w pliku: `base` (podstawa, stały rozmiar), `shaft` (trzon, **skalowany tylko wysokością**, tekstura powtarzalna w pionie), `top` (czubek, stały). Origin środek podstawy na y=0, +Z przód, metry. Do każdego opis w `points.txt`: nazwa, wysokość referencyjna, średnica/szerokość referencyjna, zakres skalowania.
- Już są: `c_chimney`, `c_silo`, `c_tank` (przerób na części `base/shaft/top` i dopisz do `points.txt`).
- Nowe: `c_water_tower` (wieża ciśnień: trzon + zbiornik, 25 m), `c_crane_gantry` (dźwig bramowy, rozpiętość 20 m), `c_church_tower` (wieża kościelna z hełmem, 30 m), `c_mast` (maszt/słup radiowy, 40 m kratownica), `c_street_lamp` (latarnia uliczna, 7 m), `c_power_pylon` (słup linii WN, 30 m), `c_transformer` (stacja transformatorowa, 3x3x4 m), `c_fuel_pump`.

## D. Zasady i wynik
- Budżety PS2 (ASSUMPTION, guide sekcja 2/5): modele punktowe 300-1500 trójkątów, elementy dachów 30-300, tekstury 256-512 px. Podaj faktyczne liczby w `done.md`.
- Skrypt: rozszerz `Tools/ps2_industry.py` lub osobny `Tools/ps2_buildings.py` (Blender 5.3.1 w tle: `D:\SteamLibrary\steamapps\common\Blender\blender.exe -b --python <skrypt>`). Wyniki do gry: `Source/assets/pack/ps2_buildings/{tiling_texture,model}/`; `.blend` do `Models/blend/`, podglądy do `Models/preview/`; wpisy w `SOURCES.md` i `claudeAssets.md`.
- **Nie podpinasz modeli do gry ani stacji** (decyzja właściciela z etapu 1): zrobi to Developer; potrzeby kodu do `Models/needs_dev.md`, a format plików `facades.txt` i `points.txt` opisz tam dokładnie (kolumny, jednostki), bo Developer czyta generator z tych plików.
- Po zadaniu: `RAPORT DLA PLAN:` (3-6 zdań) na końcu `Models/done.md`. Pytania do właściciela jednym blokiem.
- Kolejność: A (3 klasy na próbę: `tenement`, `house`, `industrial`, pokaż zrzuty), potem C (nowe modele), potem reszta klas A i B.

## Doprecyzowanie 2026-12-18 (odpowiedzi PLAN na pytania Modelarza)
1. **Paczki.** `ps2_buildings` to **nowa paczka, którą tworzysz Ty** (elewacje, dachy, elementy dachów, obiekty punktowe, `facades.txt`, `points.txt`). `ps2_industry` zostaje dla modeli niezmiennych (`c_hall_sawtooth`, `c_warehouse`, `c_container20*`). `c_chimney`, `c_silo`, `c_tank` przebudowujesz w częściach i **przenosisz do `ps2_buildings/model/`** (stare wersje w `ps2_industry` usuń, żeby nie było dwóch assetów o tej samej nazwie; zaktualizuj `claudeAssets.md`, `SOURCES.md`, `needs_dev.md`).
2. **Skalowanie punktowe = wariant (b).** Generator skaluje: wysokość tylko część `shaft` w osi Y (część `top` przesuwa się w górę o różnicę, `base` bez zmian), średnicę równomiernie w XZ całą bryłę. Rozbij modele na osobne obiekty o nazwach dokładnie `base`, `shaft`, `top` (cokół, gzyms, drabinka, rura należą do `base`/`top`). UV `shaft` w pionie powtarzalne co `tile_v_m` metrów (generator przelicza V po skalowaniu).
3. **`points.txt`:** plik tekstowy w `Source/assets/pack/ps2_buildings/model/points.txt`, jedna linia na model, kolumny rozdzielone spacją/tabulatorem, `#` = komentarz:
   `nazwa  ref_wysokość_m  ref_średnica_m  część_skalowana  min_skala_wys  max_skala_wys  tile_v_m`
   np. `c_chimney 30 3.0 shaft 0.5 2.0 6`. Wysokość ref. = całkowita wysokość modelu (od y=0 do czubka), średnica ref. = największy wymiar w XZ.
4. **`facades.txt`:** `Source/assets/pack/ps2_buildings/tiling_texture/facades.txt`, kolumny: `klasa  plik  kolumny  wiersze  komórka_szer_m  komórka_wys_m`, np. `tenement facade_tenement 4 3 4 3`. **Układ atlasu klasy:** 4 kolumny (warianty) x 3 wiersze (0 parter, 1 piętro, 2 ściana bez otworów), komórka 256 x 192 px (4 x 3 m), atlas 1024 x 576 px, kafle łączą się poziomo bez szwu; warianty: okno pojedyncze, okno podwójne, balkon/witryna (zależnie od klasy), ściana pusta. Tak samo dla wszystkich 11 klas, żeby generator miał jedną regułę.
5. **Dachy:** `roof_*` to **tylko tekstury** (256x256, 4 x 4 m); geometrię dachu liczy generator. Elementy dachów (komin domowy, wywietrznik, lukarna, świetlik, klimatyzator, antena) to osobne małe modele w `ps2_buildings/model/`.
6. **Styl:** wszystkie nowe modele scenerii (także rekwizyty torowiska) w stylu **PS2** jak `c_*`. Istniejące rekwizyty PSX (`pack/785`: ławka, wiata, semafory) zostają, jak zostaną przebudowane, to osobne zlecenie. Pojazdy: nie ruszać, styl pojazdów zdecyduje właściciel.

**Status doprecyzowania (2026-12-18):** wykonane: `ps2_buildings` (komin/silo/zbiornik w częściach, 11 elewacji, 8 dachów, 6 elementów dachów, `points.txt`, `facades.txt`, `roofs.txt`); szczegóły dla DEV: `needs_dev.md`, wymiary: `done.md`.
