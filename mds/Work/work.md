# work.md (dawne NOW): bieżące zadanie Developera

Stan 2026-12-19. Zrobione i wpisane w `done.md`: B (Bugs.md), import E3D (SM42 44 s -> 5 s), pierwsza wersja GUI Nowej jazdy, S1.2: klasy budynków z `classes.txt`, obiekty z OSM (`man_made`, `power`, `street_lamp`) jako modele `c_*`, kontenery/zbiorniki/silosy na `landuse=industrial`. Release v1.0.2 wydany (zip czeka na upload, patrz niżej).

## Zasada sieci (właściciel ma ograniczony internet)
Każde pobranie i każdy upload powyżej 10 MB: najpierw zapytaj właściciela o potwierdzenie. Dotyczy też pusha na GitHuba z dużymi plikami (modele, paczki, zip). Małe commity/pushe kodu i tekstu bez pytania.

## Do zrobienia
1. **S1.2 dokończenie** (`Plan/Stages/S1.2.md`, `Models/needs_dev.md`, `Models/done.md`):
   - Tagi: `building:colour`, `roof:colour`, `roof:shape`, `building:material`, `building:part`; relacje wielokątne z dziurami (dziedzińce); `amenity=fuel`, `shop=`.
   - Elewacje i dachy modułowe: ściany z kafli wg `facades.txt` (4 x 3 m, wiersze parter/piętro/bez otworów, wariant z hasza ściany), dach z `roofs.txt`, elementy dachów (`c_roof_*`), barwienie wg `building:colour`. Brak tekstur klasy = obecny wygląd.
   - Bogatsze tereny: `landuse` (residential, commercial, retail, farmland, farmyard, cemetery, allotments, grass, meadow), `leisure` (park, playground, pitch), `natural=water/wetland`, `amenity=parking` z własnymi materiałami; `barrier=` (wall, fence, hedge) jako płoty/murki.
   - Semafory `ps2_rail` (`c_semaphore`, `c_semaphore_dwarf`) w generatorze/torach.
   - Test: stacje przemysłowe (Łazy, Zawiercie, `test1-4` z `assets/osm/`, tylko pliki lokalne: ban IP overpass), zrzuty przed/po, budżet klatki. Raport `RAPORT DLA PLAN:` na końcu `done.md`.
2. **Import paczek CC0** (Kenney City Kit Industrial, PS1/PSX Industrial Pack #1, Elegant Crow): czeka, aż właściciel wrzuci je do `C:/Users/hamax/Downloads` (nie ma ich tam); sam niczego nie pobieraj. Po wrzuceniu: rozpakuj do osobnych pustych folderów, nic nie uruchamiaj, wpis do `SOURCES.md` (URL, CC0, data).
3. **S3.5 Nowa jazda:** po ocenie wyglądu przez właściciela (zrzuty `mds/Work/shots/`) dopracowanie: cache miniatur na dysku, wagony w kroku "Czym", dalsze uwagi.
4. **Release v1.0.2:** zip `build/785-1.0.2-windows.zip` (103 MB) dorzucić do release (upload > 10 MB: tylko po potwierdzeniu właściciela, gdy będzie miał internet). Opcjonalnie wpis na Discorda po dodaniu zipa (`Tools/discord_release.ps1 -Version 1.0.2 -Send`).
5. Po wszystkim wpis do `done.md`; pytania o niejasności zgłoś jednym blokiem.
