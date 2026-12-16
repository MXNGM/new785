# Architektura i moduły

## Architektura

Zależności tylko w dół:

```
game/                       UI, kamera, komendy, edytor, rysowanie
  ↓
world/  dyn/  rail/  sim/  render/  debugui/   (physics/, net/ później)
  ↓
assets/  rhi/ (interfejs) → rhi_gl/ (OpenGL 4.5)   [rhi_vk później]
  ↓
platform/ (GLFW)  →  core/ (log, assert, Result, uchwyty, I/O binarne, ścieżki)
```

Twarde zasady:
- **Symulacja nie zna renderera.** `rail/`, `dyn/`, `sim/`, `world/` nie includują `render/`
  ani `rhi/`. Renderer tylko czyta stan.
- **Stały krok 60 Hz** z akumulatorem; render interpoluje. Podsystemy mogą tykać rzadziej
  (dzielniki ticku).
- **Każda zmiana stanu gry to komenda** (`game/src/commands.hpp`): mała struktura POD
  z tickiem i id gracza. Input → komenda → kolejka → symulacja. Edycje toru przez komendy
  z pozycjami, nie id. To fundament multiplayera.
- **Duży świat**: pozycje w `double` albo „odcinek + s”. Render camera-relative we floatach,
  reversed-Z, depth 0..1.
- **`gl*` tylko w `engine/rhi_gl/`.**

## Moduły

| Moduł | Zawartość |
|---|---|
| `core` | log, `Result<T>`, `TE_ASSERT`, I/O binarne, ścieżki |
| `platform` | okno, input, sysinfo |
| `rail` | krzywe Béziera, `TrackNetwork` (węzły, zwrotnice z numerami), `advance` = jedyne miejsce znające topologię, `TrackAnchor` |
| `dyn` | `VehicleDef`, `Train`/`stepTrain`, hamulec zespolony (`air_brake`, bar/L), trakcja, poślizg/piasek, `TrainSystem` (wiele składów, sprzęganie), `vehicle_io` (`.veh`) |
| `world` | kafel `.785t` (binarny, sekcje), stacja `.stn` (`station_file.hpp`, opis formatu w nagłówku) |
| `assets` | DDS, glTF → dane CPU (bez GPU) |
| `osm` | generator stacji z OSM (M5.6): gzip, JSON Overpass, GeoJSON, `generateStation` → tekst `.stn`, scalanie regeneracji |
| `rhi`, `rhi_gl`, `render`, `debugui` | grafika, ImGui |

Moduł = `engine/<mod>/include/te/<mod>/` + `src/`, rejestrowany `te_add_module`
w `engine/CMakeLists.txt`. Przestrzeń nazw `te::<mod>`.

Gra (`game/src`, biblioteka `game785_common`; `785.exe` = `game/src/main.cpp`, `785editor.exe` = `editor/main.cpp`
z oknem generatora `generator_panel.cpp`): `app.cpp` (UI, kamera, rysowanie, skan modów), `demo_sim.cpp`
(symulacja, obsługa komend), `track_editor.cpp`, `track_visuals.cpp`. Geometria stacji
(ukresy, połączenia torów, drabinki) w `te/rail/station_layout.hpp`. Testy komend edytora:
`tests/editor_tests.cpp` (kompiluje `demo_sim.cpp` do `te_tests`).

Narzędzia: `Tools/texcook` (PNG → DDS), `Tools/osm_station.py` (OSM → `.stn`, przycina perony
≥ 1.75 m od osi toru; overpass-api.de bywa przeciążony, działa `overpass.private.coffee`).
Generator stacji M5: `Tools/station_generator/index.html` (rysujesz wielokąt na mapie OSM, zapis GeoJSON) i `Tools/station_gen.py --polygon x.geojson --out ...stn` (tory, złącza, perony, drogi, budynki, drzewa; cache w `Tools/osm_cache/`, test: `python3 -m unittest discover -s tests -p "test_*.py"`).

## Zależności

Nowe biblioteki śmiało proponować, ale **właściciel sprawdza każdą przed dodaniem** (nazwa, wersja, licencja,
rozmiar, po co). Po zgodzie: wiersz w tabeli + `mds/Work/DECISIONS.md`.

| Biblioteka | Do czego | Status |
|---|---|---|
| GLFW, glad2, GLM, Dear ImGui, Tracy, doctest | okno, GL, matematyka, UI, profiler, testy | w użyciu |
| stb, cgltf | tekstury, glTF | w użyciu |
| Jolt Physics | chodzenie gracza, swobodne obiekty (NIE pociągi) | **zatwierdzona, do dodania w M4** |
| miniaudio | dźwięk (import pojazdów MaSzyny, `mds/Docs/Documentation/E3D_IMPORT_dF.md`) | zatwierdzona (2026-12-09) |
| GameNetworkingSockets / ENet | sieć | później, pytać |

Pobieranie: `FetchContent` w `cmake/Dependencies.cmake` z przypiętym tagiem/commitem.
Pliki danych (`.veh`, `.stn`) są tekstowe, własny format — bez biblioteki JSON.

