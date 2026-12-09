# Notatka przekazania — projekt 785 / TEngine

Stan na 2026-12-09. Wersja krótka; plan: `docs/ROADMAP.md`, decyzje: `docs/DECISIONS.md`, SCS: `docs/SCS.md`, zasady pracy i architektura: `.claude/skills/tengine/SKILL.md`.

## Co to jest
- **785** to realistyczny symulator kolei, wąskotorowej (785 mm) i normalnotorowej.
- Działa na własnym silniku **TEngine**: C++20, OpenGL 4.5, docelowo także Vulkan.
- Logika jest stała, 60 TPS, i oparta na komendach. Wejście gracza staje się komendą w kolejce, więc kod jest gotowy pod multiplayer. Nie zmieniaj stanu symulacji poza komendami.
- Fizyka liczy się wzdłuż toru (1D), a podzespoły lokomotyw są symulowane osobno: hamulec zespolony, trakcja, poślizg.

## Zasady
- Starego repo **MXNGM/785mm** nie ruszać.
- **Nowe zależności tylko po zgodzie właściciela.** Jolt Physics jest zatwierdzony, ale jeszcze niedodany.
- Commity i push robi właściciel.
- Komunikacja jest po polsku i krótko. Edytuj fragmenty plików, nie przepisuj całych.
- Wartości, których nie da się potwierdzić w źródłach, oznaczaj w kodzie jako `ASSUMPTION`.

## Budowanie i uruchomienie
Pełne komendy i flagi: `.claude/skills/tengine/references/build.md`. W skrócie:
```
cmake --preset windows
cmake --build build/windows --config RelWithDebInfo
build/windows/bin/RelWithDebInfo/te_tests.exe        # 39/39 testów zielonych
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
- **M0–M3 są gotowe.** Obejmują:
  - silnik, tor, zwrotnice i edytor;
  - pociąg, sprzęgi i hamulec zespolony;
  - SM42, Lxd2 i WLs150 (sztywna rama, tylko hamulec dodatkowy, wagony tylko z ręcznym);
  - poślizg i piasecznicę oraz stan szyny (sucha, mokra, liście);
  - wózki i osie rysowane prowizorycznie.
- **Następne jest M4.** Trzeba dodać Jolt (przez FetchContent w `cmake/Dependencies.cmake`, wzorując się na istniejących zależnościach), a potem:
  - kontroler postaci i chodzenie;
  - wsiadanie do lokomotywy;
  - klikanie w kabinie i bindy.
- **Później:**
  - stacja Łazy (jest schemat i dane w OSM);
  - obrotnice: na schematach to kółko z kreską;
  - zapis peronów w mapach `.785t`, bo dziś mapa ich nie trzyma;
  - serwer TCP dla pulpitu **SCS-1** (port 7424) i semafory, zobacz `docs/SCS.md`.
  - Generatora pulpitów SCS **nie robić**, to decyzja właściciela.

## Pułapki
- `std::format` z `i8` drukuje znak, nie liczbę. Rzutuj na `int`.
- Na dobrych warunkach (sucha szyna) nominalna siła nie może dawać poślizgu. Limit jest w `tractiveEffort`.
- Wiele parametrów WLs150 i Lxd2 to `ASSUMPTION` i trzeba je zweryfikować ze źródłami (`docs/vehicles/wls150.md`).
- W repo jest dużo niezacommitowanych zmian (M1–M3). Przed większą pracą poproś właściciela o commit.
