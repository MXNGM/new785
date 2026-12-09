# Build, uruchomienie, weryfikacja wizualna

## Build

VS2022 (MSVC). CMake i Ninja są w VS:
`C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\`.

```
cmake --preset windows                    # po dodaniu nowych plików .cpp też
cmake --build --preset windows-release    # albo windows-debug
ctest --preset windows-release            # albo bin/<Config>/te_tests.exe
```

- Presety: `windows`, `windows-profile` (Tracy + asercje), `windows-asan`.
  Wyniki: `build/windows/bin/<Config>/785.exe`, `te_tests.exe`.
- Flagi: `/W4 /WX /permissive- /utf-8 /Zc:__cplusplus /MP /arch:AVX`; Release `/O2 /GL /LTCG`.
- **Gdy 785.exe jest uruchomiony** (`tasklist | grep 785.exe`), linker padnie z LNK1104 —
  buduj wtedy Debug.

## Uruchomienie i weryfikacja wizualna

```
785.exe --station czestochowa [--loco wls150]
785.exe --camera origin|boxes|far|train|station|ladder --screenshot out.png --frames 90
        [--no-vsync] [--throttle N] [--map plik.785t] [--editor] [--station <stem>]
        [--hide-ui] [--export-vehicles]
```

Po zmianach w renderze zrób screenshot i obejrzyj PNG. Shadery: `assets/shaders/`
(`#include`, `TE_BINDING(g,s)`).

Uwaga: `docs/HANDOFF.md` podaje też wariant `cmake --build build/windows --config RelWithDebInfo`
(wyniki w `build/windows/bin/RelWithDebInfo/`). Oba działają.
