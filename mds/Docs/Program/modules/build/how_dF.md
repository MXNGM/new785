# Build, uruchomienie, weryfikacja wizualna

## Build

VS2022 (MSVC). CMake i Ninja są w VS:
`C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\`.

```
# z katalogu Source/ (tam leży CMakePresets.json; build ląduje w ../build/windows)
cmake --preset windows                    # po dodaniu nowych plików .cpp też
cmake --build --preset windows-release    # albo windows-debug
ctest --preset windows-release            # albo bin/<Config>/te_tests.exe
```

- Presety: `windows`, `windows-profile` (Tracy + asercje), `windows-asan`.
  Wyniki: `build/windows/bin/<Config>/785.exe` (katalog 785/build), `te_tests.exe`.
- Flagi: `/W4 /WX /permissive- /utf-8 /Zc:__cplusplus /MP /arch:AVX`; Release `/O2 /GL /LTCG`.
- **Gdy 785.exe jest uruchomiony** (`tasklist | grep 785.exe`), linker padnie z LNK1104 —
  buduj wtedy Debug.

## Uruchomienie i weryfikacja wizualna

```
785.exe --station czestochowa [--loco wls150]
785.exe --camera origin|train|station|ladder --screenshot out.png --frames 90
        [--no-vsync] [--throttle N] [--map plik.785t] [--editor] [--station <stem>]
        [--hide-ui] [--export-vehicles]
```

Po zmianach w renderze zrób screenshot i obejrzyj PNG. Shadery: `assets/shaders/`
(`#include`, `TE_BINDING(g,s)`).

Uwaga: `docs/HANDOFF.md` podaje też wariant `cmake --build build/windows --config RelWithDebInfo`
(wyniki w `build/windows/bin/RelWithDebInfo/`). Oba działają.

## Build się zawiesza (cl.exe bez postępu CPU)
Po crashu komputera lub przerwanym buildzie zostają osierocone `cl.exe`/`Tracker.exe`/`mspdbsrv.exe` i
uszkodzony `vc143.pdb`; kolejny build wisi albo linker zgłasza LNK1285/LNK4020. Naprawa (PowerShell):
1. `Stop-Process -Name cl,Tracker,mspdbsrv,MSBuild -Force`
2. usuń `build\windows\game\game785.dir\RelWithDebInfo\vc143.pdb` i `*.obj` (analogicznie dla innego
   projektu) oraz uszkodzony `*.pdb` w `bin\RelWithDebInfo`
3. przed buildem ustaw świeży serwer PDB: `$env:_MSPDBSRV_ENDPOINT_ = [guid]::NewGuid().ToString()`
4. buduj w tle (`Start-Process cmake ... -RedirectStandardOutput log`) i sprawdzaj postęp, zamiast czekać.
`cmake` nie jest w PATH basha: używaj PowerShell z dopisaną ścieżką VS (patrz wyżej).

## Chmura / Linux (kontrola, nie prawdziwy build)
Sesje w chmurze nie mają MSVC. Do kontroli kompilacji, testów i screenshotów jest
`Tools/linux_check/CMakeLists.txt` (clang, ostrzeżenia jako błędy, GLFW X11):
```
sudo apt-get install -y libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
cmake -S Tools/linux_check -B /tmp/lc -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang
ninja -C /tmp/lc && /tmp/lc/bin/te_tests        # też /tmp/lc/bin/785editor i stationgen (M5.6)
xvfb-run -a -s "-screen 0 1600x900x24" /tmp/lc/bin/785 --station bedzin --editor --camera plan --hide-ui --screenshot /tmp/s.png --frames 30
```
Mesa (llvmpipe) daje GL 4.5. Clang nie łapie wszystkich ostrzeżeń `/W4` (np. konwersji): przed oddaniem
sprawdź też `-Wshadow -Wconversion` na zmienionych plikach. Build MSVC robi właściciel.


## Układ 785/ (po restrukturyzacji 2026-12-16)
`Source/` = kod + `assets/` + `third_party/` + `CMakeLists.txt` + `CMakePresets.json`; `cmake/` (moduły CMake), `Tools/`, `build/`, `mds/`. `bar` (w korzeniu) buduje i uruchamia. Gra szuka `assets` w górę od exe i w `Source/assets`. Paczka do uruchomienia: `Tools\package.ps1` -> `buildelease\` (`-ForRelease -Version X` dodaje zip bez modeli pojazdów). Publikacja: `Tools\publish.ps1` (main bez .claude i mds, remote-m pełna kopia).
Uwaga: cache CMake wskazuje sources zależności w `build/_old_windows/_deps` (FETCHCONTENT_SOURCE_DIR_*); nie kasuj tego folderu, albo skonfiguruj od nowa z siecią.
