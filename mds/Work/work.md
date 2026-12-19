# work.md (dawne NOW): bieżące zadanie Developera

Stan 2026-12-19. Zrobione i wpisane w `done.md`: B (Bugs.md), import E3D (SM42 44 s -> 5 s), pierwsza wersja GUI Nowej jazdy, S1.2: klasy budynków z `classes.txt`, obiekty z OSM (`man_made`, `power`, `street_lamp`) jako modele `c_*`, kontenery/zbiorniki/silosy na `landuse=industrial`. Release v1.0.2 wydany (zip czeka na upload, patrz niżej).

## Zasada sieci (właściciel ma ograniczony internet)
Każde pobranie i każdy upload powyżej 10 MB: najpierw zapytaj właściciela o potwierdzenie. Dotyczy też pusha na GitHuba z dużymi plikami (modele, paczki, zip). Małe commity/pushe kodu i tekstu bez pytania.

## Dane testowe (zmiana 2026-12-19, decyzja właściciela)
Usunięte wszystkie mapy i światy poza jednym: zostają stacje `bedzin`, `dabrowa_gornicza`, `zawiercie` (`assets/mods/stations/`, dane OSM w `assets/osm/*.json.gz`) i świat `zaglebie.wld` (te trzy stacje, linki 0-1 i 1-2). Skasowane (nieodwracalnie): `test1-4` (stn, .gen, geojson, json 180 MB), `maps/*.785t`, `testowy_swiat.wld`, `ts2.wld`; z gita usunięte (do odzyskania z historii): `wroclaw_glowny`, `czestochowa_osobowa`, `bedzin_lagisza`, `scenarios/last.scn`. Wszystkie testy generatora i świata rób na tych trzech stacjach. Nie dodawaj dużych danych. Zrób commit usunięć (gałąź `dev`).

## Do zrobienia
0. **PRIORYTET: S1.3 dane OSM legalnie i niezawodnie** (`Plan/Stages/S1.3.md`, sekcja "DECYZJA PLANU"; właściciel zatwierdził 2026-12-19). Diagnoza: nie ma bana, publiczne serwery Overpass są przeciążone (502/500/504). Zrób po kolei:
   - **E0:** lista serwerów w `GeneratorPanel::startFetch` bez zdublowanego `kumi`/`private.coffee`, kolejność wg `/api/status`, exponential backoff, brak ponawiania po 4xx, cache wyniku po obszarze (plik w `assets/osm/`), jedno żądanie na stację, komunikat z kodem błędu i radą (użyj pliku).
   - **E1:** własny czytnik `.osm.pbf` w `engine/osm` **bez nowych bibliotek** (PBF: blob header + blob zlib + protobuf; inflate jest w `engine/osm/src/gzip.cpp`, sprawdź czy da się użyć dla zlib; `DenseNodes`, `Way`, `Relation`); wynik do struktury `OsmData` jak z Overpass JSON. Przebiegi: węzły w bbox obszaru, drogi i relacje dotykające obszaru, brakujące węzły tych dróg; tylko tagi potrzebne generatorowi. Wynik zapisuj do `assets/osm/<nazwa>.json` (istniejący cache). Test: ta sama stacja z PBF i z istniejącego JSON (bedzin, dabrowa_gornicza, zawiercie), porównaj wyniki generatora.
   - **E2:** w generatorze wybór źródła: plik OSM (PBF) albo internet (Overpass), dialog wyboru pliku, zapamiętanie ścieżki w ustawieniach, pasek postępu przebiegów, domyślnie plik, jeśli ustawiony.
   - **E3:** napis "© współtwórcy OpenStreetMap, ODbL" widoczny w grze (ekran Info/ustawienia i w generatorze), plik z licencjami/podziękowaniami w repo, instrukcja w `Docs/Documentation/tools` "skąd wziąć dane" (Geofabrik).
   - **Zdjęcia satelitarne Esri usuń** (`server.arcgisonline.com` w `game/src/map_tiles.cpp`, `TileSource::Satellite`, przełącznik tła w `generator_panel.cpp`): regulamin Esri nie pozwala na takie użycie w wydaniu; zostaje mapa OSM (`tile.openstreetmap.org`, poprawny User-Agent, cache, podpis jest). Usuń też zapis cache `Source/assets/osm/tiles/` z kafelkami Esri, jeśli są.
   - **Nic nie pobieraj z internetu** (właściciel 2026-12-19: ograniczony internet, nie chce pobierania ekstraktów PBF). Czytnik PBF pisz i testuj na plikach, które właściciel sam dostarczy; do tego czasu testuj na istniejących `assets/osm/*.json`. Katalog `Source/assets/osm/pbf/` jest w `.gitignore`.
   - Stan końcowy: generowanie stacji z lokalnego PBF działa bez internetu; Overpass tylko opcja. Raport `RAPORT DLA PLAN:` (3-6 zdań) na końcu `done.md`.
1. **S1.2 dokończenie** (`Plan/Stages/S1.2.md`, `Models/needs_dev.md`, `Models/done.md`):
   - Tagi: `building:colour`, `roof:colour`, `roof:shape`, `building:material`, `building:part`; relacje wielokątne z dziurami (dziedzińce); `amenity=fuel`, `shop=`.
   - Barwienie wg `building:colour` / `roof:colour`: wymaga koloru wierzchołków (MeshVertex nie ma) albo osobnych materiałów; do decyzji. Elementy dachów (`c_roof_*` modele: komin, lukarna, antena) jeszcze nie stawiane.
   - Bogatsze tereny: `landuse` (residential, commercial, retail, farmland, farmyard, cemetery, allotments, grass, meadow), `leisure` (park, playground, pitch), `natural=water/wetland`, `amenity=parking` z własnymi materiałami; `barrier=` (wall, fence, hedge) jako płoty/murki.
   - Semafory `ps2_rail` (`c_semaphore`, `c_semaphore_dwarf`) w generatorze/torach.
   - Test: stacje przemysłowe (Będzin, Dąbrowa Górnicza, Zawiercie z `assets/osm/`, tylko pliki lokalne: ban IP overpass), zrzuty przed/po, budżet klatki. Raport `RAPORT DLA PLAN:` na końcu `done.md`.
2. **Import paczek CC0** (Kenney City Kit Industrial, PS1/PSX Industrial Pack #1, Elegant Crow): czeka, aż właściciel wrzuci je do `C:/Users/hamax/Downloads` (nie ma ich tam); sam niczego nie pobieraj. Po wrzuceniu: rozpakuj do osobnych pustych folderów, nic nie uruchamiaj, wpis do `SOURCES.md` (URL, CC0, data).
3. **S3.5 Nowa jazda:** po ocenie wyglądu przez właściciela (zrzuty `mds/Work/shots/`) dopracowanie: cache miniatur na dysku, wagony w kroku "Czym", dalsze uwagi.
4. **Release v1.0.2:** zip `build/785-1.0.2-windows.zip` (103 MB) dorzucić do release (upload > 10 MB: tylko po potwierdzeniu właściciela, gdy będzie miał internet). Opcjonalnie wpis na Discorda po dodaniu zipa (`Tools/discord_release.ps1 -Version 1.0.2 -Send`).
5. Po wszystkim wpis do `done.md`; pytania o niejasności zgłoś jednym blokiem.
