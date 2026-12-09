---
name: tengine
description: Zasady pracy nad TEngine / grą "785" — realistycznym symulatorem kolei (C++20, OpenGL z myślą o Vulkanie, fizyka wzdłuż toru, symulacja podzespołów lokomotyw, świat z kafelków-stacji, przyszły multiplayer). Używaj przy KAŻDEJ pracy w tym repozytorium: planowanie, kod, CMake, shadery, fizyka, mapa, review.
---

# TEngine / 785 — skill projektu

Silnik i gra: symulator kolei "z krwi i kości". Gracz prowadzi realistycznie symulowane
lokomotywy, chodzi pieszo, wsiada do kabiny i siada w fotelu. Świat składa się ze stacji
łączonych jak kafelki (w stylu Train Driver 2). Na razie singleplayer, docelowo multiplayer.

Pełny plan, etapy i decyzje są w `docs/ROADMAP.md`. Przeczytaj go przed rozpoczęciem pracy
i aktualizuj, gdy coś się zmieni.

## Jak pracujemy (najważniejsze)

1. **Rozmowa po polsku.** Kod, identyfikatory i komentarze w kodzie po angielsku.
2. **Krok po kroku.** Pracujemy jednym etapem z `docs/ROADMAP.md` naraz. Przed większą
   decyzją (nowa biblioteka, format pliku, zmiana architektury) pytasz użytkownika.
   Drobne rzeczy decydujesz sam i mówisz, co wybrałeś.
3. **Każdy krok kończy się działającym buildem** (Debug i Release bez ostrzeżeń)
   i, jeśli to możliwe, testem albo czymś widocznym do odpalenia.
4. **Decyzje zapisujemy** w sekcji „Dziennik decyzji” w `docs/ROADMAP.md`
   (data, decyzja, powód).
5. **Wydajność to wymaganie, nie dodatek.** Zanim coś przyspieszysz, zmierz (Tracy).
   Nie wprowadzaj kodu, który alokuje w każdej klatce albo w każdym ticku symulacji.
6. **Stare repo `MXNGM/785mm` jest tylko do czytania.** Nigdy nic w nim nie zmieniaj.
7. **Nie dodawaj zależności bez pytania.** Lista zatwierdzonych jest niżej.

## Sprzęt

**Minimum (MUSI działać, preset „niski”, 60 TPS symulacji):**
- CPU: **Intel Xeon E5-1650 (v1, Sandy Bridge-EP)**: 6 rdzeni / 12 wątków, 3.2 GHz.
  **Ma AVX, NIE ma AVX2, FMA ani F16C.** Kompilujemy maksymalnie z `/arch:AVX`.
  Nie używaj intrinsics AVX2/FMA.
- GPU: **GTX 960 z 2 GB VRAM** (Maxwell, OpenGL 4.6). Twardy budżet VRAM
  **≤ 1.5 GB** na presecie niskim: tekstury kompresowane BC (BC1/BC3/BC5/BC7),
  streaming mipów, presety jakości, brak „wszystko naraz w VRAM”.
- RAM: celujemy w **≤ 4 GB** zajętości procesu na presecie niskim (założenie
  min. 8 GB w systemie).

**Typowy (użytkownika): RTX 2070, 16 GB RAM.** Na nim wyższe presety.

Budżet klatki: 16.6 ms. Budżet ticku symulacji: **≤ 4 ms** dla całego świata
na jednym rdzeniu (cel), resztę oddajemy renderowi.

## Ustalenia o grze

- Rozstaw na start: **785 mm** (Górnośląskie Koleje Wąskotorowe). W kodzie rozstaw
  jest parametrem toru i pojazdu, nigdy stałą.
- Pierwsza lokomotywa testowa: **WLs150 (oznaczenie PKP Lyd2)**, spalinowa.
- Świat: kafle-stacje, **każda stacja ma połowę szlaku** do sąsiada.
- Multiplayer docelowo z rolą **dyżurnego ruchu**, więc kafel musi mieć model
  sterowania ruchem (semafory, zwrotnice z napędami, przebiegi, blokada).
- Kabina: **myszka** (klikanie w elementy 3D) **+ bindy klawiszowe**, gdy gracz
  jest w kabinie.
- **Stacje buduje się w grze** (edytor wbudowany w grę, nie zewnętrzne narzędzie).
- UI: Dear ImGui (ze stylem gry) dla edytora, menu i paneli, a lekki własny HUD
  później, jeśli będzie potrzebny.

## Architektura w skrócie

Warstwy. Zależności idą tylko w dół, nigdy w górę ani w bok bez interfejsu:

```
game/            gra: komendy gracza, kabina, UI, tryby kamery, edytor (tryb gry)
  ↓
world/  sim/  rail/  physics/  render/  net/(później)
  ↓
assets/   rhi/ (interfejs)  →  rhi/gl/ (backend OpenGL 4.5)  [rhi/vk/ później]
  ↓
platform/ (okno, input — GLFW)
  ↓
core/ (log, assert, pamięć, uchwyty, matematyka, czas, zadania)
```

Twarde zasady:
- **Symulacja nie zna renderera.** `rail/`, `sim/` i `world/` (część logiczna) nie
  includują niczego z `render/` ani `rhi/`. Renderer tylko CZYTA migawkę stanu.
- **Stały krok symulacji**: 60 Hz, akumulator czasu, render interpoluje między
  dwoma ostatnimi stanami. Podsystemy mogą mieć własne częstotliwości będące
  dzielnikami ticku (np. termika co 6 ticków = 10 Hz, zużycie co 60 = 1 Hz).
- **Wszystko, co zmienia stan gry, to komenda** (`ThrottleCommand`,
  `SetSwitchCommand`, `EnterCabCommand`…). Komenda jest małą strukturą POD,
  da się ją zserializować, ma numer ticku i id gracza. Input → komendy → kolejka
  → symulacja. Żadnych bezpośrednich zapisów do stanu z warstwy input/UI.
  To fundament pod multiplayer (serwer autorytatywny).
- **Duży świat**: kafel ma do 10×10 km, więc floaty w pozycjach świata nie wystarczą
  (ulp floata przy 8 km to ok. 1 mm, co daje drgania). W symulacji pozycje są w `double`
  albo jako „odcinek toru + odległość s (double)”. Render działa **względem kamery**
  (camera-relative) we floatach, z **reversed-Z** i depth 0..1 (`glClipControl`).
- **Renderer przenośny na Vulkana**: żadnych wywołań `gl*` poza `engine/rhi/gl/`.
  Szczegóły w `references/rhi.md`.

Fizyka i model pojazdów są opisane w `references/simulation.md`. Przeczytaj ten plik
przed pracą w `rail/` lub `sim/`.

## Struktura katalogów

```
CMakeLists.txt, CMakePresets.json
cmake/            CompilerOptions.cmake, Dependencies.cmake
engine/
  core/ platform/ rhi/ rhi/gl/ render/ assets/
  rail/ sim/ world/ physics/ net/
game/             main.cpp, commands/, player/, cab/, ui/, editor/
tools/            narzędzia pomocnicze (konwersja modeli/tekstur do BC itp.)
assets/           shaders/, vehicles/, tiles/, models/, textures/
tests/            testy jednostkowe (doctest)
docs/             ROADMAP.md i inne dokumenty projektowe
```

Przestrzeń nazw silnika: `te::` (`te::rail`, `te::sim`, `te::rhi`, …).
Gra: `game::`.

## Zależności (zatwierdzone / planowane)

| Biblioteka | Do czego | Status |
|---|---|---|
| GLFW | okno, input | zatwierdzona |
| glad2 (GL 4.5 core) | loader OpenGL | zatwierdzona |
| GLM | matematyka (`GLM_FORCE_DEPTH_ZERO_TO_ONE`, bez AVX2) | zatwierdzona |
| Dear ImGui | debug, panele dev, edytor | zatwierdzona |
| Tracy | profiler | zatwierdzona |
| doctest | testy | zatwierdzona |
| cgltf + stb_image | modele glTF, tekstury | planowana (M1) |
| Jolt Physics | chodzenie gracza, swobodne obiekty (NIE pociągi) | planowana (M4) |
| JSON (do wyboru) | definicje pojazdów, ustawienia | do decyzji |
| miniaudio | dźwięk | później |
| GameNetworkingSockets / ENet | sieć | później |

Zależności pobieramy przez CMake `FetchContent` z przypiętym tagiem lub commitem.

## Build

Visual Studio 2022 (MSVC), CMake z presetami. CMake i Ninja są w VS:
`C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\`.

```
cmake --preset windows                      # konfiguracja (Debug + RelWithDebInfo)
cmake --build --preset windows-debug        # albo windows-release
ctest --preset windows-debug
```

Presety konfiguracji: `windows`, `windows-profile` (Tracy + asercje),
`windows-asan`. Build/test presety: `windows-debug`, `windows-release`
(RelWithDebInfo), `windows-profile`, `windows-asan`. Wyniki:
`build/<preset>/bin/<Config>/785.exe`. Moduł = `engine/<mod>/include/te/<mod>/` +
`src/`, rejestrowany przez `te_add_module` w `engine/CMakeLists.txt`.
Backend GL to moduł `rhi_gl` (jedyne miejsce z `gl*`).
Flagi MSVC: `/W4 /permissive- /utf-8 /Zc:__cplusplus /MP /arch:AVX`, w Release
`/O2 /Ob2 /GL` + `/LTCG`. Ostrzeżenia traktujemy jak błędy w kodzie silnika
(nie w zależnościach).

## Styl C++ (skrót, szczegóły w `references/cpp.md`)

- C++20. Typy `PascalCase`, funkcje i zmienne `camelCase`, pola `m_camelCase`,
  stałe `kName`, pliki `snake_case.hpp/.cpp`, `#pragma once`.
- RAII wszędzie. Własność przez `std::unique_ptr` albo wartość. **Unikamy
  `std::shared_ptr`** (koszt atomowego refcountu i niejasna własność); dozwolony tylko
  w kodzie narzędzi i ładowania assetów, jeśli naprawdę potrzebny.
- Zasoby silnika (mesh, tekstura, pojazd, odcinek toru) są identyfikowane
  **uchwytami** (`Handle<T>`: indeks + generacja), nie wskaźnikami.
- **Brak wyjątków w gorących ścieżkach** (tick symulacji, klatka renderu).
  Błędy ładowania zwracają `Result<T>` lub kod błędu. Asercje (`TE_ASSERT`) na
  niezmienniki.
- Dane trzymamy jako dane: tablice struktur POD / SoA dla rzeczy iterowanych co tick.
  Unikamy wirtualnych wywołań per obiekt per tick.
- Zero alokacji w ticku i w klatce (arena per klatka, prealokowane bufory,
  `reserve`). Tracy pokazuje alokacje, więc sprawdzaj.

## Lista kontrolna przed oddaniem kroku

- [ ] Build Debug i Release przechodzi bez ostrzeżeń.
- [ ] Testy przechodzą (`ctest`).
- [ ] Brak `gl*` poza `rhi/gl/`, brak includów renderu w `rail/`, `sim/`, `world/`.
- [ ] Zmiana stanu gry idzie przez komendę.
- [ ] Nic nie alokuje w pętli ticku ani klatki.
- [ ] Nowe zasoby GPU mieszczą się w budżecie GTX 960 / 2 GB (preset niski).
- [ ] Jeśli dotyczy wydajności: pomiar w Tracy przed i po.
- [ ] `docs/ROADMAP.md` zaktualizowany (status etapu, nowe decyzje).
- [ ] Krótkie podsumowanie dla użytkownika po polsku: co zrobione, jak odpalić, co dalej.
