# Notatka przekazania — projekt 785 / TEngine

Stan na 2026-12-11. Priorytet: `docs/roadmap/NOW.md`, przegląd: `docs/ROADMAP.md`, decyzje: `docs/DECISIONS.md`, SCS: `docs/SCS.md`, zasady pracy i architektura: `.claude/skills/tengine/SKILL.md`.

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
build/windows/bin/Debug/te_tests.exe                 # 88/88 testów zielonych (Debug)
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
- Roadmapy od nowa: `docs/roadmap/NOW.md` (teraz), `T0`–`T10`, `Tbd.md`, `CD.md`, `DONE.md` (nie czytać). Stare M*.md usunięte.
- Assety w `assets/pack/<paczka>/<typ>/` (`game/src/asset_packs.hpp`, opis `assets/pack/SOURCES.md`).

## Pułapki
- `std::format` z `i8` drukuje znak, nie liczbę. Rzutuj na `int`.
- Na dobrych warunkach (sucha szyna) nominalna siła nie może dawać poślizgu. Limit jest w `tractiveEffort`.
- Wiele parametrów WLs150 i Lxd2 to `ASSUMPTION` i trzeba je zweryfikować ze źródłami (`docs/vehicles/wls150.md`).
- Pułapka builda: po crashu `cl.exe` wisi (zakleszczenie z `mspdbsrv`). Naprawa w `.claude/skills/tengine/references/build.md`. `cmake` nie jest w PATH basha, używaj PowerShell.
- W chmurze (Linux) da się zbudować i odpalić grę clangiem pod Xvfb (Mesa GL 4.5): osobny CMakeLists poza repo, opis w `references/build.md`.

## Stan bieżący (2026-12-11, `main` = `dev`)
- Wszystko wypchnięte do `main` (decyzja właściciela): kod, `assets/pack/{baseanim,baseplayer,footsteps,untamed_nature}`, `docs/img`,
  modele SM42 i 430Wa, kopia `assets/mods/_backup_vehicles_2026-12-10` bez folderów `model/` (te zostają lokalnie).
- **Edytor (T2 zrobione):** undo obejmuje całą scenę (`DemoSim::Snapshot`), miarka `\`, obrót węzła w 9 (`,` `.`),
  budynki/drogi/drzewa `'` (przesuń, obróć, usuń), złącza `;`, połączenie na łuku, regeneracja OSM scala tor per odcinek
  (`te/osm/station_merge.hpp`, fallback: tor w całości). Drabinka na łuku → `CD.md`.
- **T3 zrobione:** malowanie podłoża `/` (`te::world::PaintCell`, rekord `gp`, `SceneryVisuals::rebuildPaint`), generator daje startowe
  malowanie z OSM, asfaltowe przejazdy (`addLevelCrossings`), `--camera at:x,y,z,yaw,pitch`.
- **T3.5 UI alfa zrobione:** styl polskiej kolei (żółty plakat odjazdów, granat tablic), Bahnschrift + Segoe UI z Windows
  (`assets/fonts/ui.ttf` / `display.ttf` mają pierwszeństwo). `game/src/ui_theme.*` (styl, `ui::menuRow` z animacją i stanem
  wybrania, `ui::toast`, `ui::DebugStyle`), `game/src/main_menu.*` (menu, pauza Esc, ustawienia: Obraz/Wygląd/Dym/Dźwięk/Klawisze,
  ekran ładowania). `game/src/new_journey.*`: ekran „Nowa jazda” (stacje z danymi, skład z dowolnych pojazdów, klik na mapie
  stacji = gdzie stoi, Obróć, start w kabinie / z zewnątrz; `--new-journey`); stary launcher pod „Zaawansowane” i `--launcher`.
  Głośności `volume.train` / `volume.ambient` w `settings.txt`. Edytor: pasek narzędzi u góry (`drawEditorToolbar`), panel narzędzia
  po prawej (`drawToolPanel`). Mapa (M) bez ramki ImGui. Nazwy stacji i wyjazdów w `.stn` z polskimi znakami.
- **Release:** `v0.1.0-alpha` na GitHubie (zip bez modeli pojazdów; bez modelu pojazd = bryła). Modele `model/` tylko lokalnie.
  Gałęzie: tylko `main` i `dev` (stare `claude/*` w `QC/backup_branches/*.bundle`).
- Właściciel nie chce w UI tekstów-podpowiedzi (np. „F1 debug”): objaśnienia tylko w rozmowie.
- **T4 zrobione:** `game/src/map_tiles.*` (kafelki OSM / Esri, libcurl w wątku, `assets/osm/tiles/`), generator (`generator_panel.*`) na pełnym ekranie w stylu gry, kozły i numery torów z OSM na mapie. `ui::heading/bigButton/chip/tile/textLink` w `ui_theme`.
- **T5 zrobione:** `te/world/world_file.*` (świat `.wld`, `placeStation`, `snapPlacement`, `assembleWorld`), `App::buildWorld/refreshWorldScenery/saveGame`, `game/src/world_creator.*`, światy w `new_journey.*`, `assets/mods/worlds/zaglebie.wld`. `--world <nazwa>`, `--world-creator`.
- **Generator (po T5):** sam pobiera dane OSM przy „Generuj” (`GeneratorPanel::startFetch`, Overpass z serwerami zapasowymi, libcurl, `assets/osm/<nazwa>.json`); wyjazdy to punkty na mapie (podgląd w tle `pollPreview`), klik → nazwa trafia do złącza w `.stn`. Przy testach jedno pobranie małego obszaru (ban IP na overpass-api.de).
- **Narzędzia w menu głównym:** edytor, generator, kreator światów (uruchamiają `785editor.exe` z flagą, `launchEditorProcess(flag)`), import pojazdu E3D (`ImportPanel` w stylu gry, w `App::m_import`).
- **Release `v0.2.0-alpha`:** zip z `tools/` (Python, `texcook.exe`, `stationgen.exe`, `tools/README.md`), bez modeli pojazdów. Paczka budowana w `QC/release/785/` (git archive `assets tools README.md`, bez `_backup_vehicles_*` i `tools/linux_check`).
- **Wczytywanie kawałkami (2026-12-16):** gra (bez `--editor`) ładuje mapę w tle: `game/src/map_loader.*` (`loadMap`, `LoadedMap`), `App::applyLoadedMap`, `finishScenario`, pasek postępu (`m_loadProgress`). `game/src/world_stream.*`: `ChunkStore` (kawałki 1024 m), `SceneryStreamer` (wątki robocze, pełne kawałki do 2,6 km, atrapy do 8 km, wysyłanie na GPU porcjami 4 ms). `SceneryVisuals::buildChunk/buildFarChunk/uploadMesh`, `TrackVisuals::buildChunk(farOnly)`, `VegetationField` (drzewa stref liczone na kawałek). Edytor stacji przełącza się na pełną scenerię (`materializeStreamed`), w świecie edytora nie ma. Szybki parser `.stn` (`from_chars`).
- **Inne z 2026-12-16:** suwak „Zasięg drzew” (`trees.distance`), prosty dym (600 kłębów, bez w kabinie, suwaki tylko w debugu), perony z relacji OSM, złącza świata dociągane przy szczelinie < 1 m, nazwy `.wld` ASCII, „Nowa jazda” odświeża listy, import: zakładka MaSzyna (folder główny → `dynamic\pkp`, niekompatybilne na czerwono).
- **Changelog:** `CHANGELOG.md` + strona `MXNGM/hoppe-org-pl`, plik `785/changelog.html` (zrzuty w `785/zdjecia/changelog/`). Przy każdym większym release dopisać.
- **Release v0.3.0-alpha: NIE zrobiony.** `main` = `dev` do `15ebd92`; zakładka MaSzyna (`35c99b8`) jest tylko na `dev`. Do zrobienia: ff `main` do `dev`, paczka w `QC/release/785/` (git archive `assets tools README.md CHANGELOG.md`, bez `_backup_vehicles_*`, `tools/linux_check`, `model/` pojazdów; exe gry i edytora, `texcook.exe`, `stationgen.exe` w `tools/`), zip, release przez GitHub API (token z `git credential fill`), prerelease.
- Pułapka: przerwany build zostawia uszkodzony exe (np. 2 MB `785editor.exe`); wtedy usunąć exe i zbudować znowu. Build nie przejdzie, gdy gra jest uruchomiona.
- Następny krok: release v0.3.0-alpha (za zgodą właściciela, już ją dał), potem `docs/roadmap/NOW.md` od góry (granice sąsiednich stacji w generatorze).

## Stan bieżący (wcześniej)
- **Pojazdy `.785m` i F3 (2026-12-09, `dev`):** import E3D w C++ (`engine/assets/src/e3d_import.cpp`, `model785.cpp`; przycisk
  „Importuj E3D” w launcherze, zakładki „Nowy model” i „Dodaj malowanie”; headless `785.exe --import-e3d <e3d> <vehicles>/<nazwa> [skin=numer,...]`).
  Pojazd = `assets/mods/vehicles/<nazwa>/<nazwa>.veh` + `model/` (`model.785m`, `tex/`, `skins/`, `skins.txt`, `normals/`, `sounds/`);
  `model/` jest w `.gitignore` (licencja MaSzyny) oprócz `sm42` i `430wa` (w repo od 2026-12-11, decyzja właściciela); inne pojazdy importować lokalnie: `785.exe --import-e3d I:\MaSZyna\dynamic\pkp\sm42_v1\6d.e3d assets\mods\vehicles\sm42 "6d-099=099,6d-1076=1076"`.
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
- Launcher: sekcja „Konfiguracje” (zapis/wczytanie `mods/scenarios/configs/<nazwa>.scn`).
- **M5.6 (w toku):** edytor osobno: `785editor.exe` (`bar editor`, `editor/main.cpp`, biblioteka `game785_common`),
  okno „New station from OSM” (`game/src/generator_panel.*`), generator w C++ `te::osm` (`engine/osm`) i narzędzie
  `stationgen` (jak `station_gen.py`; test zgodności `python -m unittest tests.test_station_gen_cpp`). Regeneracja scala
  ręczne zmiany przez `<stacja>.stn.gen` (`te/osm/station_merge.hpp`), tor per odcinek. Edytor (2026-12-10): `\` miarka,
  `'` budynki/drogi/drzewa (przesuń, obróć, usuń), `;` złącza, obrót węzła w 9 (`,` `.`), undo obejmuje całą scenę.
  UI alfa (T3.5): `game/src/ui_theme.*` (styl, czcionki, `ui::DebugStyle`), `game/src/main_menu.*` (menu, pauza, ustawienia).
  Malowanie podłoża `/` (T3): `te::world::PaintCell`, rekord `gp`, `SceneryVisuals::rebuildPaint`; przejazdy: `addLevelCrossings`.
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

## Stan bieżący (2026-12-09, `dev`)
- Cel sesji: sprzątanie scenerii, paczki assetów, SM42 z MaSzyny w całości (kabina, światła, dźwięk, rozruch), LOD drzew. `NOW.md` pusty.
- Zrobione: `assets/pack/` (`game/src/asset_packs.hpp`); E3D bez z-fightingu, LOD części wg odległości, wnętrze i kabina (`.785m` v5),
  ruchome i klikalne kontrolki kabiny (kółko myszy: nastawnik/kran/nawrotnik; klik: przełączniki; przytrzymanie: START/STOP/czuwak/syrena),
  koła, lampy po geometrii, czerwone świecą na czerwono, światła i pompy tylko z baterią, podświetlenie przyrządów (F3 PODSW/KABINA);
  kamera w kabinie (C: pociąg → kabina → swobodna, `--camera cab`, z `driver1sitpos`); malowanie w launcherze (`v sm42@6d-099`);
  dźwięk (miniaudio, `te::audio`, `game/src/loco_sound.cpp`, import pisze `model/sounds.txt`); SM42 `brake_notches = 5`
  (-1..-5 = hamulec dodatkowy), rozruch z opóźnieniem wzbudzenia i krzywą mocy (`diesel.excitation_*`, `power_exponent`, `hyperbola_speed_ms`);
  impostory drzew od 200 m (`game/src/tree_impostor.cpp`, `Renderer::setInstanceSetCellRange`), FXAA, suwak FOV (F1).
- Po zmianie importera przeimportować SM42: `785.exe --import-e3d I:\MaSZyna\dynamic\pkp\sm42_v1\6d.e3d assets\mods\vehicles\sm42 "6d-099=099,6d-1076=1076"`.
- Flagi: `--no-debug`, `--dashboard`, `--cab-panel`, `--lights N` (1 = Pc1, 2 = 3 białe, >2 = maska), `--mute`, `--camera cab`. Syrena: H / lewy klik na dźwigni w kabinie (niski, `horn1`), J / prawy klik (wysoki, `horn2`).
- Testy: `te_tests` 80/80, Python 12/12, build bez ostrzeżeń.
- Niesprawdzone w grze: ruch kół, LOD części z daleka, kierunek obrotu kontrolek, odsłuch dźwięków, wydajność na GTX 960.
- Nieśledzone (właściciela): `assets/pack/{baseanim,baseplayer,footsteps,untamed_nature}/`, `docs/img/`; nie commitować bez polecenia.
- Zasada: na koniec zadania przejrzeć NOW, T0–T10, Tbd, TbdAudio, CD; zrobione → `DONE.md`.
- **Final touche (2026-12-09, commit 8b00a0e):** płynny ruch kontrolek kabiny (`App::animateCabControls`, wykładniczo: dźwignie 11/s,
  manometry 5/s, lampki od razu); Hasler co 0,25 s + cykanie i dźwięk mechanizmu (`tick`/`tacho` w `sounds.txt`, importer w `writeSoundList`);
  glow w `mesh.frag` normalizuje kolor (czerwone lampy już nie bieleją); `kSunColor {1.08, 0.88, 0.66}`; ambient `game/src/ambient_sound.*`
  (`pack/*/ambient/ambient.txt`, las = ≥40 drzew w 60 m, w kabinie −70%), `AudioEngine::unload/setSpatial`, `LocoSound::clear` nie zwalnia już wszystkiego.
- Niesprawdzone w grze: czerwone końcówki (wymagają baterii), odsłuch Haslera i ambientu. Domyślne Look ze zdjęcia właściciela wpisane.
- `dev` zmergowany do `main` za zgodą właściciela (2026-12-09).
- **Import i niebo (2026-12-09, `dev`):** launcher „Importuj E3D” → domyślnie tryb automatyczny (plik `.mmd`/`.fiz`/`.e3d`, wszystkie malowania,
  `.veh` z `.fiz`: `engine/dyn/src/fiz_import.cpp`), „Ręczny import” jak dawniej; opcja PS1/PS2 uruchamia `tools/ps2_vehicle` (Python).
  Headless: `785.exe --import-e3d <.mmd|.fiz|.e3d> <vehicles>/<nazwa> all`. Niebo: `game/src/sky.hpp`, `assets/pack/soft_skies/sky/sky.txt`,
  `sky.frag` (equirect), promienie w `tonemap.frag`; domyślnie `sky_day_cumulus`, `--sky-turn -80`.
- Dźwięki: nie dobierać z innych pojazdów (np. pisk z EN57 do SM42), tylko z własnego `.mmd`.
- **Sesja 2026-12-10:** kompresor PS1/PS2 `tools/ps2_vehicle/` (decymacja QEM z UV, tekstury z paletą, skórki 512 px; launcher: opcja „Styl PS1/PS2”);
  import auto (`game/src/import_panel.*`, `engine/dyn/src/fiz_import.cpp`, `engine/assets/src/e3d_import.cpp`: skórki z `.mat`, nazwy z `/`);
  niebo/promienie/Look (`game/src/sky.hpp`, `renderer.*`, `sky.frag`, `tonemap.frag`, `assets/pack/soft_skies/`); moire: `track_visuals.cpp` (podkłady do 72 m), anizotropia 16×.
  Build Release bez ostrzeżeń, `te_tests` 81/81. Komendy: `785.exe --import-e3d <.mmd> <vehicles>/<nazwa> all`, `--sky <nazwa> --sky-turn <deg>`.
- Katowice: wygenerowane i na prośbę właściciela usunięte (w OSM większość torów to `railway=construction`). **Ban na overpass-api.de**:
  nie pobierać danych OSM samemu, tylko z plików w `assets/osm/` albo od właściciela.
- **Import folderu i Lokomotywownia (2026-12-10, `dev`):** launcher „Importuj E3D” (auto) bierze **cały folder** MaSzyny
  (`te::assets::scanVehicleFolder` / `importVehicleFolder`): każdy `.mmd` = wariant (`model/<wariant>.785m`, ten sam e3d+kabina = jeden plik),
  malowania z `textures.txt` (`<malowanie>.dds|.mat=<mmd>,…,<nazwa>`), wymienne tekstury 2–4 z `<malowanie>,N.mat` → `skins/<malowanie>,N.dds`.
  `skins.txt`: `stem<TAB>numer<TAB>wariant<TAB>plik` (stare 2-kolumnowe działają). Headless: `785.exe --import-e3d <folder> <vehicles>/<nazwa>`.
  Kompresor PS1/PS2: `python -I tools/ps2_vehicle/ps2_vehicle.py <folder> <out>` robi w `<out>` mini-MaSzynę (`dynamic/…`, `textures/`, `folder.txt`).
  Lokomotywownia: przycisk w launcherze / `--depot [pojazd@malowanie]` (`App::startDepot`, `DemoSim::setViewOnly`: tylko światła/bateria/pauza).
  Dźwięki tylko z wariantu domyślnego (Tbd). Testy 81/81.
- Pułapka: `te_dyn.pdb` wychodzi „uszkodzony” (LNK4020) nawet po czystym, szeregowym buildzie; exe działa, przyczyna nieznana.
  `te_tests` w RelWithDebInfo pada na ICE (LTCG, `binary_io.cpp`, LNK1000) mimo czyszczenia: testy puszczaj w Debug
  (`cmake --build build/windows --config Debug --target te_tests`, 82/82).
- Lokomotywownia: usuwanie pojazdów/malowań, wagony działają; „Show debug objects” w F1; `--scenario <plik.scn>` startuje grę z scenariusza.
  Koniec toru zatrzymuje skład czołem skrajnego pojazdu (`stepTrain`). Impuls/EZT odłożone (Tbd).
- Roślinność: `assets/pack/retro_nature` (krzaki = rodzaj 2, trawa = rodzaj 3, `te::world::kGrassVariant`), regeneracja
  `python -I tools/retro_nature.py <retro_nature_pack> --out assets/pack/retro_nature` + `texcook … nature.dds --format bc3`.
  Trawa: `GrassField` (`vegetation.*`) robi płaty `grass_patch` co 2,2 m w 200 m od kamery (renderer obcina do widoku), odświeżanie co 20 m
  (`App::kGrassRadius`, `kGrassRefresh`, `SceneryVisuals::rebuildGrass`).
- Następny krok: właściciel przeimportuje pojazdy przez folder (ST44, 430wa, SM42) i obejrzy je w Lokomotywowni; potem T0.
- **Dźwięki (2026-12-10):** `writeSoundList` czyta też `airsound*`, `unbrake`, `emergencybrake`, `sand`, `releaser`, `compressor`, `fuelpump`,
  `brake:` (pisk), sprzęg/węże, `horn1|horn2` (+`soundset`), `soundinc/sounddec/soundN` kontrolek (`ctl`/`ctlpos` = id `kCtl*`).
  Format w `game/src/loco_sound.hpp`. Przeliczenie samych dźwięków: `785.exe --import-sounds <plik.mmd> <pojazd>/model`
  (zrobione dla sm42, ST44, 303d). Głośności `ASSUMPTION`, czekają na odsłuch (TbdAudio). Ambient bez `calm_nature_sounds` (woda).
- Głośność (2026-12-10, po odsłuchu właściciela): master 0,45 (trzaski), przełączniki 0,15, dźwignie 0,12, syk ~0,35, w kabinie silnik/jazda ×0,35;
  pętle narastają/gasną w 0,5 s (`LocoSound::loop`, `fade`). Odluźniacz `kReleaser` 2 → 10 (zwalnia loko w ~1–2 s).
- Kabina tłumi dźwięki z zewnątrz: głośność ×0,3 i wspólny filtr dolnoprzepustowy 1. rzędu 2,5 kHz (`AudioEngine::setMuffled`/`setMuffleCutoff`,
  `ma_lpf_node`); bez filtra: zawór FV4a, przełączniki, Hasler. Przyciski F3 (syrena, odluźniacz, piasek) działają mimo przejęcia klawiatury przez ImGui.
  Widok z kabiny obraca się razem z lokomotywą (`m_cabHeading`).
- **T0 (2026-12-10):** `.785m` v6 (punkty `smoke`), kontrolki `kCtlBogie1/2` (kąt [rad], liczony w `submitScene` z kierunku toru pod `pivot.z`),
  `kCtlCoupler1/2` + `kMotionHidden`, `kCtlBattery`, `kCtlSand`. Dym: `App::m_smoke` (kostki z alfą → dithering w `mesh.frag`).
  Reflektory: `Renderer::addSpotLight` (4 stożki w `FrameConstants`, `spotLight()` w `common.glsl`, w dzień ×0,15).
  Te funkcje wymagają ponownego importu pojazdu; `model.785m` SM42, ST44, 303D już podmienione (stare w scratchpadzie sesji).
- Hamulce z `.fiz` (`fiz_import.cpp`): `MaxBP`/`TareMaxBP` w barach (MPa gdy `MaxBP` < 1,5), siła = 0,15 × nacisk klocków z `BCN/BCR/BCM/BRE` (`ASSUMPTION`), bez układu `MBF`.
  Istniejące `.veh` naprawia `785.exe --fix-brakes <plik.fiz> <plik.veh>` (zmienia tylko pola hamulca).
- Render: zestawy instancji = jeden multi-draw na zestaw (`cmd::DrawIndexedIndirect`, pozycje instancji względem `InstanceSet::origin`,
  shader wymaga `GL_ARB_shader_draw_parameters`). LOD: tor > 500 m pas, budynki/drogi > 600 m paleta, las > 1,5 km bryły (`kCarpetDistance`).
- Pomiar: `785.exe --scenario assets\mods\scenarios\last.scn --autostart --no-vsync --screenshot x.png --frames 2000` wypisuje w logu `perf`
  średnie ms części klatki (pomija pierwsze 120). Uwaga: liczba klatek do zrzutu to `--frames` (nie `--screenshot-frame`).
- Pojazdy: tylko `sm42` i `430wa`; stare w `assets/mods/_backup_vehicles_2026-12-10` (z kopią `last.scn`).
