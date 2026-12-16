# core (`Source/engine/core`)
Pliki: types, result (wynik/błąd), assert, arena, handle, log, clock, binary_io (I/O binarne), paths (`te::core::findAssetsDir`: `$TE_ASSETS_DIR` albo szukanie `assets` w górę od exe), profiler (Tracy opcjonalnie).
Zasady: bez wyjątków w ścieżkach gorących, `Result<T>`; zero alokacji w ticku i klatce (arena).
