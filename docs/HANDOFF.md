# Notatka przekazania — projekt 785 / TEngine

Stan na 2026-12-09. Wersja krótka; bieżący etap: `docs/roadmap/M4-normalny-tor.md`, przegląd: `docs/ROADMAP.md`, decyzje: `docs/DECISIONS.md`, SCS: `docs/SCS.md`, zasady pracy i architektura: `.claude/skills/tengine/SKILL.md`.

## Co to jest
- **785** to realistyczny symulator kolei, wąskotorowej (785 mm) i normalnotorowej.
- Działa na własnym silniku **TEngine**: C++20, OpenGL 4.5, docelowo także Vulkan.
- Logika jest stała, 60 TPS, i oparta na komendach. Wejście gracza staje się komendą w kolejce, więc kod jest gotowy pod multiplayer. Nie zmieniaj stanu symulacji poza komendami.
- Fizyka liczy się wzdłuż toru (1D), a podzespoły lokomotyw są symulowane osobno: hamulec zespolony, trakcja, poślizg.

## Zasady
- Starego repo **MXNGM/785mm** nie ruszać.
- **Nowe zależności tylko po zgodzie właściciela.** Jolt Physics jest zatwierdzony, ale jeszcze niedodany.
- Pracujesz na gałęzi `dev`: commity i push do `dev` rób sam. Do `main` tylko za zgodą właściciela.
- Komunikacja jest po polsku i krótko. Edytuj fragmenty plików, nie przepisuj całych.
- Wartości, których nie da się potwierdzić w źródłach, oznaczaj w kodzie jako `ASSUMPTION`.

## Budowanie i uruchomienie
Pełne komendy i flagi: `.claude/skills/tengine/references/build.md`. W skrócie:
```
cmake --preset windows
cmake --build build/windows --config RelWithDebInfo
build/windows/bin/RelWithDebInfo/te_tests.exe        # 53/53 testów zielonych
```

## Struktura
| Katalog | Zawartość |
|---|---|
| `engine/core` | wynik/błąd, I/O binarne, ścieżki |
| `engine/platform` | okno, wejście |
| `engine/rhi`, `rhi_gl`, `render` | grafika |
| `engine/rail` | sieć torowa: krzywe Béziera, węzły, zwrotnice, pozycja na torze |
| `engine/dyn` | dynamika: `VehicleDef`, pociąg, hamulce, trakcja, poślizg, pliki `.veh` |
| `engine/world` | kafle `.785t` (binarne), stacje `.stn` (tekst) |
| `game/src` | `app.cpp` (UI ImGui, kamera, rysowanie), `demo_sim.cpp` (symulacja, obsługa komend), `commands.hpp`, edytor toru |
| `assets/mods/stations/**.stn` | stacje: Będzin Łagisza oraz Częstochowa Osobowa (z OSM, 130 peronów) |
| `assets/mods/vehicles/**.veh` | pojazdy: Lxd2, WLs150, SM42, wagony |
| `assets/mods/tracks/**.txt` | prefaby rozjazdów (PKP), `user.txt` = własne gracza |
| `assets/mods/consists/default.txt` | skład gracza do czasu launchera (M4.5) |
| `tools/osm_station.py` | generator `.stn` z OpenStreetMap |
| `tests/` | testy doctest |

## Stacje to dane, nie kod
- Gra sama skanuje `assets/mods/stations/` (z podfolderami do 5 poziomów, tak samo `mods/vehicles` i `mods/tracks`), a przyciski stacji w panelu generują się z plików.
- Nowa stacja to nowy plik i **nie wymaga kompilacji**.
- Format jest opisany w `engine/world/include/te/world/station_file.hpp`. Rekordy to `s`, `j`, `w`, `gauge`, `start`, `p`. Nieznany rekord jest błędem.
- Generowanie z OSM (komenda jest w historii, w nagłówku skryptu):
  `python tools/osm_station.py --json <cache.json> --out assets/mods/stations/x.stn --origin <lat> <lon> --box ...`
  - overpass-api.de bywa przeciążony. Działa mirror `https://overpass.private.coffee/api/interpreter`.
  - Skrypt przycina perony tak, żeby krawędź była co najmniej 1,75 m od osi toru.

## Stan roadmapy
- **M0–M4 są gotowe** (M0–M3: `docs/roadmap/DONE.md`, M4: `docs/roadmap/M4-normalny-tor.md`).
- **Resztki etapów** (brak danych, materiałów, testu na Windows) są w `docs/roadmap/M+.md`. Czego nie da się
  skończyć, dopisz tam, zamiast zostawiać etap otwarty.
- **Teraz tylko normalny tor (1435 mm).** Wąski tor (785) jest zamrożony: kod zostaje, gra go nie wczytuje.
- **M4.5 launcher** (wybór mapy, skład, rozstawienie wagonów, Graj): osobny wątek, plik `docs/roadmap/M4.5-launcher.md`.
- Kolejne etapy, każdy w osobnym pliku w `docs/roadmap/`: M5 generator stacji z OSM,
  M6 świat z kafli, menu i zapis gry, M7 gracz i kabina (Jolt), M8 GUI, M9 SCS-1 (test),
  M10 SRK. `BACKLOG.md` to „Później” i „Kiedyś”.
- `docs/ROADMAP.md` to przegląd dla właściciela: nie czytaj go na starcie, tylko aktualizuj w nim status.
- Stacje testowe dla M5 i M6: Będzin i Dąbrowa Górnicza.
- Generatora pulpitów SCS **nie robić**, to decyzja właściciela.

## Pułapki
- `std::format` z `i8` drukuje znak, nie liczbę. Rzutuj na `int`.
- Na dobrych warunkach (sucha szyna) nominalna siła nie może dawać poślizgu. Limit jest w `tractiveEffort`.
- Wiele parametrów WLs150 i Lxd2 to `ASSUMPTION` i trzeba je zweryfikować ze źródłami (`docs/vehicles/wls150.md`).
- Pułapka builda: po crashu `cl.exe` wisi (zakleszczenie z `mspdbsrv`). Naprawa w `.claude/skills/tengine/references/build.md`. `cmake` nie jest w PATH basha, używaj PowerShell.
- W chmurze (Linux) da się zbudować i odpalić grę clangiem pod Xvfb (Mesa GL 4.5): osobny CMakeLists poza repo, opis w `references/build.md`.

## Stan bieżący
- **Pojazdy `.785m` i F3 (2026-12-09, `dev`):** import E3D w C++ (`engine/assets/src/e3d_import.cpp`, `model785.cpp`; przycisk
  „Importuj E3D” w launcherze, zakładki „Nowy model” i „Dodaj malowanie”; headless `785.exe --import-e3d <e3d> <vehicles>/<nazwa> [skin=numer,...]`).
  Pojazd = `assets/mods/vehicles/<nazwa>/<nazwa>.veh` + `model/` (`model.785m`, `tex/`, `skins/`, `skins.txt`, `normals/`, `sounds/`);
  `model/` jest w `.gitignore` (licencja MaSzyny), SM42 trzeba zaimportować lokalnie: `785.exe --import-e3d I:\MaSZyna\dynamic\pkp\sm42_v1\6d.e3d assets\mods\vehicles\sm42 "6d-099=099,6d-1076=1076"`.
  Zostały tylko SM42 i `430wa`; narrow gauge bez pociągu. Reflektory: L (`SetLightsCommand`), F3 = klikalny pulpit (`App::drawCabPanel`) z wyborem malowania;
  UV z E3D bez odwracania. `sm42.veh` poprawiony wg `6d.fiz`. Folderu `I:\MaSZyna` nie modyfikować (tylko odczyt).
  Zostało (`roadmap/M+.md`): animacje kół/sprzęgów, dźwięk (skopiowane, nie grają), tekstury 2048 do zmniejszenia, `.fiz`→`.veh`, kabina 3D, wybór malowania w launcherze/komendach.
  Opcje do zrzutów: `--lights N`, `--cab-panel`. Testy 77/77. Komenda: `build\windows\bin\RelWithDebInfo\785.exe --station bedzin --camera train --cab-panel`.
- **Stan na koniec 2026-12-09:** praca na gałęzi `dev` (do `main` tylko za zgodą właściciela). M4, M4.5, M5, M5.6 (kroki 1-3) zrobione;
  gałąź `claude/project-thread-jol7rc` zmergowana do `dev`. Dokończone: launcher z przyciskami „Edytor” i „Generator”
  (`tool_launch.cpp`), panel edytora po lewej (`drawEditorWindow`), sceneria przy torach (druty, maszty, lampy, krzaki,
  kępy trawy, pas lasu, tłuczeń 128x128), generator C++ zgodny z Pythonem. Semafory wyłączone na prośbę właściciela.
  Następny krok: sprawdzić scenerię i edytor na Windows (60 FPS, klikanie narzędzi), potem M5.6 krok 4 (edycja scenerii,
  ręczne złącze), M5.5, M6.5 (generator z mapą i złączami przez klik), M6. Nieśledzone: `tools/blender/`, zmiana
  `docs/E3D_IMPORT.md` to rzeczy właściciela, nie commitować bez polecenia.
- M4 zamknięty. Krok 6 (edytor) dokończony: rozjazdy z modów i „custom”, połączenie torów, drabinka, numery torów
  i zwrotnic, kozły, uchwyty węzłów, długość/promień odcinka, ukresy i długości użyteczne, wymiary, widok 2D (F2).
  Narzędzia: 1 Lay, 2 Switch (rozjazd / połączenie / drabinka), 3 Delete, 4 Grade/cant, 5 Platform, 6 Parallel,
  7 Select/copy, 8 Numbers/buffer stops, 9 Handles.
- Mody: `assets/mods/{vehicles,stations,tracks,consists}`, opis w `te/world/mods.hpp`.
- Testy 59/59 (clang na Linuksie); build MSVC i przeklikanie nowych narzędzi na Windows do zrobienia (`M+.md`).
- Komenda: `build\windows\bin\RelWithDebInfo\785.exe --station bedzin --editor --camera plan` (widok 2D z wymiarami).
- Nieśledzone `.claude/skills/tabor/` i `tabor-dane/` to rzeczy właściciela, nie commitować bez polecenia.
- **M5 (generator stacji):** `tools/station_gen.py` (wielokąt GeoJSON z `tools/station_generator/index.html` + dane OSM
  → `.stn` z torami, peronami, trawą, drogami, budynkami, drzewami i złączami). Gra rysuje scenerię
  (`game/src/scenery_visuals.*`). Stacje: `bedzin`, `dabrowa_gornicza`, `wroclaw_glowny`; wielokąty i surowe dane OSM
  w `assets/osm/`. Regeneracja: `python tools/station_gen.py --polygon assets/osm/bedzin.geojson --json assets/osm/bedzin.json.gz --out assets/mods/stations/bedzin.stn`.
  Testy Python: `python -m unittest discover -s tests -p "test_*.py"`.
- `--station bedzin` ładuje teraz wygenerowany Będzin; ręczny Będzin Łagisza to `--station bedzin_lagisza`.
- Styl graficzny: PSX (decyzja właściciela). Łazy usunięte z planów.
- Drzewa: modele z `assets/mods/scenery/trees/` (atlas `trees.dds` + `trees.txt`, z `tools/tree_pack.py`
  i paczki `tree_pack_1.1`, której nie ma w repo); wybór modelu ze stałego seedu w `scenery_visuals.cpp`.
- Wrocław Gł.: wielokąt i dane OSM obejmują całą wschodnią głowicę; regeneracja z `--origin 51.0981461 17.0371566`.
- Klawisze: N numery torów/rozjazdów, M mapa (pusto → minimapa → pełna, przeciąganie, kółko), F2 w grze pulpit nastaw.
- Sceneria: domy z dachami (`house`), płoty (`fence`, dane `assets/osm/*_barriers.json.gz` jako drugi `--json`),
  rekwizyty (`prop`, modele w `mods/scenery/props/`, edytor: narzędzie 0).
- Płoty: modele w `mods/scenery/fences/` (`fences.txt`: rodzaj → model), pakowane `tools/prop_pack.py <x.glb ...> --out assets/mods/scenery/fences`.
- Płoty w edytorze: narzędzie „=” (łamana, rodzaj z listy, usuwanie).
- Strefy roślinności (`veg`): drzewa liczy `game/src/vegetation.cpp` z hasha; edytor narzędzie „-”, „Save station (.stn)” w panelu edytora.
- Stacje: też `majdan_krolewski` (z Podlaskiem) i `lowicz_przedmiescie` (wielokąty w `assets/osm/`, Wrocław jak wyżej z `--origin`).
- Launcher: sekcja „Konfiguracje” (zapis/wczytanie `mods/scenarios/configs/<nazwa>.scn`).
- **M5.6 (w toku):** edytor osobno: `785editor.exe` (`bar editor`, `editor/main.cpp`, biblioteka `game785_common`),
  okno „New station from OSM” (`game/src/generator_panel.*`), generator w C++ `te::osm` (`engine/osm`) i narzędzie
  `stationgen` (jak `station_gen.py`; test zgodności `python -m unittest tests.test_station_gen_cpp`). Regeneracja scala
  ręczne zmiany przez `<stacja>.stn.gen` (`te/osm/station_merge.hpp`). Zostało: edycja budynków/dróg/drzew, ręczne złącze.
  Szczegóły: `docs/roadmap/M5.6-edytor-osobno.md`.
- **Launcher** ma przyciski „Edytor” i „Generator” (`game/src/tool_launch.cpp`, flaga `--generator` w `785editor`).
- **M6.5 (do zrobienia):** generator z prawdziwą mapą, wielokąty rysowane na mapie, złącza przez klik w koniec toru (`docs/roadmap/M6.5-generator-z-mapa.md`).
- Następny krok: sprawdzić M5 w grze na Windows (wygląd, 60 FPS, Tracy), potem M5.6 (edytor jako osobny program z generatorem) i M5.5 (malowanie podłoża), potem M6.
- Wygląd: `LookSettings` w rendererze (Gouraud, niebo z gradientem, mgła, bloom, grading, 15-bit + dither),
  suwaki w panelu Render, `--ps1` włącza twarde efekty PS1. Tekstury scenerii: `assets/mods/scenery/`
  (źródła w `SOURCES.md`, PNG z `tools/psx_textures.py`); perony rysuje `game/src/platform_visuals.cpp`.

## Sceneria przy torach (2026-12-09, gałąź `dev`)
- Zrobione: perony jako wstęga, kozioł na najbliższym torze, rekord `wire` (druty sieci trakcyjnej, rysowane w
  `scenery_visuals.cpp`), maszty, lampy/ławki/wiaty na peronach (generator Python i C++ dają to samo;
  test zgodności zielony), krzaki i kępy trawy (`zoneBushes`, `zoneTufts` w `game/src/vegetation.cpp`, modele `bush` i
  `grass_tuft` z `tools/psx_models.py`), tłuczeń 128x128 z `tools/make_ballast.py` (pas żwiru przy torach cofnięty: wchodził na tory i rozjazdy), pas lasu 40 m wokół kafla
  (strefy dociągnięte w `vegetation.cpp`), drzewa stref omijają złącza. Stacje przegenerowane.
- Nie zrobione: obejrzenie na GTX 960 (60 FPS), LOD drutów, druty przy rozjazdach (sieć jest po prostu wzdłuż odcinków).
- Pułapka: MSVC czasem sypie ICE w `te_tests` (`binary_io.cpp`, LNK1000); wtedy usuń `build/windows/tests/**/*.pdb|obj`
  i `te_tests.*`, zbuduj z `bar --rebuild --no-run`.
- Semafory: wyłączone z generatorów na prośbę właściciela (modele `signal`, `signal_shunt` zostały w `mods/scenery/props`).
