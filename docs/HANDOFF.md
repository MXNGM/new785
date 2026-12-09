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
- Commity i push robi właściciel; wyjątek: gdy sam wpisze `/commit` lub `/handoff-commit`.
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
| `assets/stations/*.stn` | stacje: Będzin Łagisza oraz Częstochowa Osobowa (z OSM, 130 peronów) |
| `assets/vehicles/*.veh` | pojazdy: Lxd2, WLs150, SM42, wagony |
| `tools/osm_station.py` | generator `.stn` z OpenStreetMap |
| `tests/` | testy doctest |

## Stacje to dane, nie kod
- Gra sama skanuje `assets/stations/*.stn`, a przyciski stacji w panelu generują się z plików.
- Nowa stacja to nowy plik i **nie wymaga kompilacji**.
- Format jest opisany w `engine/world/include/te/world/station_file.hpp`. Rekordy to `s`, `j`, `w`, `gauge`, `start`, `p`. Nieznany rekord jest błędem.
- Generowanie z OSM (komenda jest w historii, w nagłówku skryptu):
  `python tools/osm_station.py --json <cache.json> --out assets/stations/x.stn --origin <lat> <lon> --box ...`
  - overpass-api.de bywa przeciążony. Działa mirror `https://overpass.private.coffee/api/interpreter`.
  - Skrypt przycina perony tak, żeby krawędź była co najmniej 1,75 m od osi toru.

## Stan roadmapy
- **M0–M3 są gotowe** (szczegóły: `docs/roadmap/DONE.md`).
- **Teraz tylko normalny tor (1435 mm).** Wąski tor (785) jest zamrożony: kod zostaje, ale gra
  ma go nie wczytywać (krok 1 w M4). Rozstaw nadal jest parametrem.
- **M4 Normalny tor w trakcie:** kroki 1–5 gotowe (SM42 na danych z DSU), krok 6 (edytor) w części (katalog rozjazdów, tory równoległe, kopiuj/przesuń); dane SM42 pochodzą z `docs/vehicles/sm42.md` (DSU). Uruchom z `--autostart`, żeby SM42 jechała od razu. Czytaj `docs/roadmap/M4-normalny-tor.md`.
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
- W repo jest dużo niezacommitowanych zmian (M1–M3). Przed większą pracą poproś właściciela o commit.

## Stan bieżący
- Cel: M4 (normalny tor 1435 mm). Kroki 1–5 gotowe, krok 6 (edytor) w części. Testy 53/53, build czysty.
- Krok 2/3: SM42 na danych z DSU (`docs/vehicles/sm42.md`, skill `/tabor`, katalog `tabor-dane/` nieśledzony), silnik w `engine/dyn/.../diesel_electric.*`, czuwak (Spacja), panel „Silnik SM42”, `--autostart`.
- Krok 4: przechyłka (format toru v3, `track_profile.hpp`), narzędzie „4 Grade / cant”. Krok 5: perony w `.785t` (`platform.hpp`, sekcja PLAT), narzędzie „5 Platform”.
- Krok 6 zrobione: katalog rozjazdów, tory równoległe („6 Parallel”), zaznaczanie/kopiuj/przesuń („7 Select / copy”, `PasteTrackCommand`, max 64 segmenty). Zostaje: krzyżownice, rozjazdy angielskie, drabinka, uchwyty węzłów, klotoida, wymiarowanie, widok 2D, podkład, numeracja torów, kozły, obrotnica. Narzędzie 7 nie było testowane wizualnie.
- Decyzje (w `DECISIONS.md`): komendy trywialnie kopiowalne (tablice o stałym rozmiarze), czuwak domyślnie wyłączony, brakujące dane zgadujemy.
- Pułapka builda: po crashu `cl.exe` wisi (zakleszczenie z `mspdbsrv`). Naprawa w `.claude/skills/tengine/references/build.md` (zamknij procesy, usuń `vc143.pdb`, ustaw `_MSPDBSRV_ENDPOINT_`, buduj w tle). `cmake` nie jest w PATH basha, używaj PowerShell.
- Komenda: `build\windows\bin\RelWithDebInfo\785.exe --station bedzin --autostart --throttle 8` (edytor: `--editor`).
- Nieśledzone `.claude/skills/tabor/` i `tabor-dane/` to rzeczy właściciela, nie commitować bez polecenia.
- Następny krok: dobić krok 6 albo przejść do M5 (generator stacji z OSM).
