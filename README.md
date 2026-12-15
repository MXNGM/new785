# 785

Realistyczny symulator kolei na własnym silniku **TEngine** (C++20, OpenGL 4.5, docelowo Vulkan),
w stylu gier z ery PS1/PS2: low-poly, małe tekstury, czytelne kolory.

![Stacja wygenerowana z OpenStreetMap](docs/img/screenshot.webp)

## Co jest w grze

- **Fizyka wzdłuż toru**: siła pociągowa, opory, poślizg i piasek, hamulec zespolony (zawory FV4a, rozrządy),
  sprzęganie składów. Pojazdy to tekstowe pliki `.veh` (masa, moc, hamulce, osie).
- **Stacje z OpenStreetMap**: zaznaczasz obszar na mapie, a generator buduje tory, rozjazdy, perony,
  drogi, budynki, płoty i zieleń. Każda stacja zawiera połowę szlaku do sąsiedniej, więc stacje łączą się w linię.
- **Edytor wbudowany w grę**: układanie i edycja torów, rozjazdy, ukresy, widok 2D, generator stacji.
- **Tabor**: SM42, wagony; import modeli z MaSzyny (E3D, skórki, normalmapy), dźwięk lokomotywy.
- **Mody**: pojazdy, stacje, składy i scenariusze to dane w `assets/mods/`, a nie kod. Grafika i dźwięki
  pochodzą z paczek w `assets/pack/` (opis i licencje w `assets/pack/SOURCES.md`).
- **W planach**: chodzenie postacią i kabina z klikanymi przełącznikami, sterowanie ruchem przez SCS-1,
  multiplayer z rolą maszynisty i dyżurnego ruchu.

## Pobierz i graj

Gotowa wersja dla Windows: [Releases](https://github.com/MXNGM/new785/releases). Rozpakuj zip i uruchom `785.exe`.
Paczka nie zawiera modeli pojazdów, więc lokomotywy i wagony są prostymi bryłami.
W paczce są też narzędzia (`tools/`: skrypty Pythona, `texcook.exe`, `stationgen.exe`), opis w `tools/README.md`.
W grze: **Menu główne → Narzędzia** (edytor i generator stacji, kreator światów, import pojazdu E3D).

## Wymagania

- Windows 10/11, Visual Studio 2022 (MSVC; CMake jest w zestawie).
- Minimum: CPU z AVX (np. Xeon E5-1650 v1), GPU z OpenGL 4.5 i 2 GB VRAM (np. GTX 960).

## Uruchomienie

Z katalogu głównego (buduje tylko wtedy, gdy źródła są nowsze niż exe):

```powershell
.\bar                                    # gra
.\bar launcher                           # launcher
.\bar game --station czestochowa --editor
.\bar editor --station bedzin            # edytor stacji z generatorem OSM
```

Ręcznie:

```powershell
cmake --preset windows
cmake --build --preset windows-release
ctest --preset windows-release
```

Gra: `build\windows\bin\RelWithDebInfo\785.exe --station bedzin`.

## Dokumentacja

| Plik | Co zawiera |
|---|---|
| [docs/ROADMAP.md](docs/ROADMAP.md), [docs/roadmap/](docs/roadmap/) | plan: priorytet teraz (`NOW.md`), etapy `T0`–`T10`, „kiedyś” (`Tbd.md`) |
| [docs/DECISIONS.md](docs/DECISIONS.md) | dziennik decyzji (co i dlaczego) |
| [docs/E3D_IMPORT.md](docs/E3D_IMPORT.md) | import pojazdów z MaSzyny |
| [docs/SCS.md](docs/SCS.md) | integracja ze sterowaniem ruchem SCS-1 |
| [tools/blender/io_import_e3d.py](tools/blender/io_import_e3d.py) | dodatek do Blendera: import modeli `.e3d` z wyborem numeru lokomotywy |
