# game-app (`Source/game/src`): rdzeń gry
Pliki: app (główna pętla, UI, kamera, rysowanie, klawisze, edytor), demo_sim (symulacja, obsługa komend, `Snapshot` do undo), commands.hpp (każda zmiana stanu = komenda), demo_track, launch_options (flagi CLI), main.
Flagi: `--station`, `--world`, `--scenario`, `--camera cab|train|plan|at:x,y,z,yaw,pitch`, `--editor`, `--no-debug`, `--dashboard`, `--cab-panel`, `--lights N`, `--mute`, `--autostart`, `--no-vsync`, `--frames`, `--screenshot`, `--depot`, `--new-journey`, `--world-creator`.
Pomiar: `--scenario <plik.scn> --autostart --no-vsync --screenshot x.png --frames 2000` (log `perf`).
Klawisze jazdy i edytora: `app.cpp` (`m_actions.bind`, `kEditorTools`).
