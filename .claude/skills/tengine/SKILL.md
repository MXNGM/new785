---
name: tengine
description: Zasady pracy nad TEngine / grą "785" — realistycznym symulatorem kolei (C++20, OpenGL z myślą o Vulkanie, fizyka wzdłuż toru, symulacja podzespołów lokomotyw, świat z kafelków-stacji, przyszły multiplayer). Używaj przy KAŻDEJ pracy w tym repozytorium: planowanie, kod, CMake, shadery, fizyka, mapa, review.
---

# TEngine / 785 — skill projektu

Symulator kolei: gracz prowadzi realistycznie symulowane lokomotywy, chodzi pieszo, wsiada
do kabiny. Świat z kafli-stacji (każda ma połowę szlaku do sąsiada). Na razie singleplayer,
docelowo multiplayer z rolą dyżurnego ruchu.

Na starcie przeczytaj tylko `docs/HANDOFF.md` (stan i pułapki) i `docs/ROADMAP.md` (krótki:
status i etapy przed nami). Resztę czytaj **na żądanie**, gdy zadanie tego dotyczy:

| Plik | Kiedy |
|---|---|
| `docs/DECISIONS.md` | przed większą decyzją, żeby jej nie powtarzać; tu dopisujesz nowe |
| `docs/roadmap/M+.md` | resztki etapów (brak danych, materiałów, testu): sprawdź przy starcie etapu; dopisz, czego nie skończysz |
| `docs/roadmap/DONE.md`, `docs/roadmap/BACKLOG.md` | historia M0–M3 / otwarte rzeczy z M2 |
| `docs/SCS.md` | tylko SCS-1 / M7 |
| `references/simulation.md` | fizyka, tory, hamulce, świat |
| `references/rhi.md` | renderer, shadery |
| `references/cpp.md` | styl C++ |
| `references/build.md` | build, uruchomienie, flagi, screenshoty |

## Jak pracujemy

1. **Rozmowa po polsku**, krótko. Kod, identyfikatory i komentarze po angielsku.
2. **Jeden etap z ROADMAP naraz.** Większe decyzje (biblioteka, format pliku, architektura)
   uzgadniasz z użytkownikiem; drobne podejmujesz sam i mówisz, co wybrałeś.
3. **Każdy krok kończy się działającym buildem** bez ostrzeżeń + testem albo czymś do odpalenia.
   Czego nie da się skończyć (brak danych, materiałów od właściciela, testu na Windows), dopisz do
   `docs/roadmap/M+.md` (co, dlaczego, czego trzeba) i zamknij etap, zamiast go wlec.
4. **Decyzje zapisujesz** w `docs/DECISIONS.md` (dopisz wiersz na końcu tabeli).
5. **Edytuj fragmenty plików** (Edit / skrypt), nie przepisuj całych.
6. **Gałąź `dev`:** commituj i pushuj do `dev` sam, bez pytania. Do `main` (merge, push, PR) tylko za wyraźną zgodą użytkownika.
7. **Repo `MXNGM/785mm` jest tylko do czytania.**
8. **Nie dodawaj zależności bez pytania** (lista niżej).
9. Wartości niepotwierdzone w źródłach oznaczaj w kodzie `ASSUMPTION`.

## Sprzęt i budżety

- Minimum (preset „niski”, MUSI działać): **Xeon E5-1650 v1** — AVX, **bez AVX2/FMA/F16C**,
  kompilujemy z `/arch:AVX`, bez intrinsics AVX2/FMA. **GTX 960 2 GB**: VRAM ≤ 1.5 GB,
  tekstury BC, streaming mipów. RAM procesu ≤ 4 GB.
- Typowy (użytkownik): RTX 2070, 16 GB RAM.
- Klatka 16.6 ms; tick symulacji całego świata ≤ 4 ms na jednym rdzeniu.
- Grafika lekka: low-poly, BC1, wierzchołek 20 B. Pojazdy na razie to klocki (decyzja użytkownika).
- **Styl graficzny: PSX** (wygląd gier z PlayStation 1, decyzja właściciela): mało wielokątów, tekstury
  ≤ 128 px (trawa 64 px), proste kolory, bez bloom/SSAO. Nowe modele i tekstury robimy w tym stylu.

## Ustalenia o grze

- Rozstaw to parametr toru i pojazdu, nigdy stała (785 mm i 1435 mm już działają).
- Lokomotywy: Lxd2, WLs150 (sztywna rama, tylko hamulec dodatkowy), SM42 (1435).
- Kabina: myszka (klikanie w 3D) + bindy. UI: Dear ImGui.
- **Treść to mody, nie kod** (`assets/mods/`, opis w `te/world/mods.hpp`): `mods/vehicles/` (`.veh`),
  `mods/stations/` (`.stn`), `mods/tracks/` (prefaby rozjazdów, `user.txt` = własne gracza),
  `mods/consists/`. Gra szuka w podfolderach do 5 poziomów. Nic w kodzie nie zna pojazdu,
  stacji ani rozjazdu po nazwie; komendy niosą geometrię (np. R i kąt rozjazdu), nie indeksy list.
- Tor można edytować w grze (edytor wbudowany, narzędzia 1–9, widok 2D F2, wymiary, ukresy).
- Sterowanie ruchem docelowo przez SCS-1 po TCP (port 7424), patrz `docs/SCS.md`.
  Generatora pulpitów SCS nie robimy.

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

Narzędzia: `tools/texcook` (PNG → DDS), `tools/osm_station.py` (OSM → `.stn`, przycina perony
≥ 1.75 m od osi toru; overpass-api.de bywa przeciążony, działa `overpass.private.coffee`).
Generator stacji M5: `tools/station_generator/index.html` (rysujesz wielokąt na mapie OSM, zapis GeoJSON) i `tools/station_gen.py --polygon x.geojson --out ...stn` (tory, złącza, perony, drogi, budynki, drzewa; cache w `tools/osm_cache/`, test: `python3 -m unittest discover -s tests -p "test_*.py"`).

## Zależności

| Biblioteka | Do czego | Status |
|---|---|---|
| GLFW, glad2, GLM, Dear ImGui, Tracy, doctest | okno, GL, matematyka, UI, profiler, testy | w użyciu |
| stb, cgltf | tekstury, glTF | w użyciu |
| Jolt Physics | chodzenie gracza, swobodne obiekty (NIE pociągi) | **zatwierdzona, do dodania w M4** |
| miniaudio | dźwięk | później, pytać |
| GameNetworkingSockets / ENet | sieć | później, pytać |

Pobieranie: `FetchContent` w `cmake/Dependencies.cmake` z przypiętym tagiem/commitem.
Pliki danych (`.veh`, `.stn`) są tekstowe, własny format — bez biblioteki JSON.

## Build i uruchomienie

Komendy, presety, flagi i weryfikacja wizualna (screenshoty): `references/build.md`.
Najważniejsze: MSVC `/W4 /WX`, po nowych `.cpp` odpal `cmake --preset windows`, a gdy `785.exe`
chodzi, buduj Debug (LNK1104). W chmurze (Linux) kontrolny build clangiem i screenshoty pod Xvfb:
`tools/linux_check/` (opis w `references/build.md`).

## Styl C++ (szczegóły w `references/cpp.md`)

- C++20. `PascalCase` typy, `camelCase` funkcje/zmienne, `m_` pola, `k` stałe,
  `snake_case` pliki, `#pragma once`.
- RAII; własność przez wartość / `unique_ptr`. Unikamy `shared_ptr`.
- Zasoby przez uchwyty (`Handle<T>`), nie wskaźniki.
- Bez wyjątków w ticku i klatce: `Result<T>`, `TE_ASSERT` na niezmienniki.
- Dane jako dane (POD/SoA), bez wirtualnych wywołań per obiekt per tick.
- **Zero alokacji w ticku i w klatce.**
- Pułapka: `std::format` z `i8` drukuje znak — rzutuj na `int`.

## Lista kontrolna przed oddaniem kroku

- [ ] Build Debug i Release bez ostrzeżeń, testy zielone.
- [ ] Brak `gl*` poza `rhi_gl/`, brak includów renderu w modułach symulacji.
- [ ] Zmiana stanu gry idzie przez komendę; nic nie alokuje w ticku ani klatce.
- [ ] Zasoby GPU mieszczą się w budżecie GTX 960.
- [ ] Wydajność: pomiar w Tracy przed i po (jeśli dotyczy).
- [ ] `docs/ROADMAP.md` (status etapu) i `docs/DECISIONS.md` zaktualizowane, niedokończone rzeczy w `docs/roadmap/M+.md`.
- [ ] Krótkie podsumowanie po polsku: co zrobione, jak odpalić, co dalej.
