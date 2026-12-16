# Handoff Developera (stan 2026-12-16)

Poprzednia pełna wersja: `Docs/other/HANDOFF_old.md` (historia sesji, nie czytać bez potrzeby).

## Projekt
785 = realistyczny symulator kolei (wąski 785 mm i normalny). Silnik TEngine: C++20, OpenGL 4.5 (docelowo Vulkan), stały krok 60 TPS, komendy, fizyka 1D wzdłuż toru, podzespoły lokomotyw symulowane osobno. Styl PSX.

## Układ repo
`Source/` kod (`engine/ game/ editor/ tests/ assets/ third_party/`), `cmake/`, `Tools/`, `build/`, `mds/` dokumenty. Moduły: `Docs/Program/modules/*/how_dF.md`. Build: `.../modules/build/how_dF.md`.

## Stan
- Wydanie v1.0.0 (prerelease GitHub). Narzędzia w grze: edytor stacji, generator OSM, kreator światów, import E3D (zakładka MaSzyna: elektrowozy, EZT i 6Dg niekompatybilne), Nowa jazda, światy `.wld`, wczytywanie kawałkami w tle (ChunkStore 1024 m, dalekie atrapy do 8 km).
- Pojazdy: tylko `sm42` i `430wa` w repo, modele (`model/`) lokalnie (licencja MaSzyny).
- Roadmapa: `Plan/RoadMap/roadmapRaw.md` i `Plan/Stages/S#.md`. Bieżące zadanie: `Work/work.md`.

## Pułapki
- `std::format` z `i8` drukuje znak: rzutuj na `int`.
- Sucha szyna: nominalna siła nie daje poślizgu (limit w `tractiveEffort`).
- Parametry WLs150 i Lxd2 to `ASSUMPTION` (`Docs/Documentation/vehicles/`).
- Build: po crashu `cl.exe` wisi (mspdbsrv); przerwany build zostawia uszkodzony exe (usuń i buduj). Nie zbuduje się przy działającej grze. `te_tests` w RelWithDebInfo pada na ICE: testy w Debug. `cmake` nie jest w PATH basha: PowerShell.
- Ban IP na overpass-api.de: dane OSM tylko z `assets/osm/` lub generatora w grze (jedno pobranie małego obszaru).
- Nieśledzone rzeczy właściciela (`assets/pack/{baseanim,baseplayer,footsteps,untamed_nature}`, `tools/blender`) nie commitować bez polecenia.
- Dźwięki tylko z własnego `.mmd` pojazdu.

## Stan bieżący
- Restrukturyzacja wykonana i wypchnięta (dev, main bez .claude/mds, remote-m pełna). Release v1.0.0 na GitHubie.
- DO ZROBIENIA PO ZMIANIE NAZWY FOLDERU TEngine -> 785: (1) w `Source/` skonfiguruj CMake od nowa: `cmake --preset windows` (cache ze starą ścieżką; usuń `build/windows` jeśli błąd; zależności są w `build/_old_windows/_deps/*-src`, podaj `-DFETCHCONTENT_SOURCE_DIR_<NAZWA>=...` albo pobierze z sieci), zbuduj `windows-release`, odpal `te_tests`; (2) skopiuj pamięć Claude z `C--Users-hamax-Desktop-QC-TEngine\memory` do `C--Users-hamax-Desktop-QC-785\memory` (katalog projektu zależy od ścieżki folderu); (3) usuń `build/_old_windows` po udanym buildzie.
- Pierwsze zadanie: `Work/work.md` (bug scenariusz bez składu, granice sąsiednich stacji w generatorze).
- `Tools/publish.ps1 -Push`: push działa, ale PowerShell zgłasza błąd przez stderr gita (poprawić: `git push ... 2>&1 | Out-Host` albo sprawdzać `$LASTEXITCODE`).
- Nieśledzone rzeczy właściciela: `mds/Marketing/`, `Source/assets/maps/`, `test*.stn`, `111arow`, `st43`, `su46`; nie commitować bez polecenia.
