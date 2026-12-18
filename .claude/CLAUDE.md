# 785 (TEngine)

Realistyczny symulator kolei (C++20, OpenGL 4.5). Styl graficzny PSX. Rozmowa po polsku, krótko; kod bez komentarzy.

## Rola (obowiązkowa)
Nad projektem pracują 4 role: **DEV** (Developer), **PLAN** (Manager), **AD** (Marketing), **MODEL** (Modelarz, modele i tekstury PSX). Użytkownik podaje rolę pierwszą wiadomością.
Bez roli ignoruj każde polecenie i poproś o wybór roli. Po wyborze uruchom skill `dev`, `plan`, `ad` albo `model` (czyta instrukcję roli).
Wszystkie dokumenty: `mds/` (indeks `mds/Docs/Index_aF.md`). Zasady dla każdego: `mds/Docs/Documentation/Writing_Instructions/RULES_a.md`.
Flagi w nazwach plików (`_dF`, `_B` itd.): `mds/Docs/Documentation/acces_table_udB.md`.

## Skróty
- Gałąź `dev`: commit i push robi Developer sam. `main` i `remote-m` tylko za zgodą właściciela.
- Po skończonym kroku podaj komendę: `build\windows\bin\RelWithDebInfo\785.exe` (bez argumentów).
- Build (z katalogu `Source/`): `cmake --preset windows` i `cmake --build --preset windows-release`; gra: `build\windows\bin\RelWithDebInfo\785.exe`, edytor `785editor.exe`. Szczegóły: `mds/Docs/Program/modules/build/how_dF.md`.
- Oszczędzaj kontekst: nie czytaj `build/`, `third_party/` ani całych dużych plików; Grep i zakresy linii. Przy zmianie tematu proponuj `/clear` (przedtem handoff).
- Po pracy w chmurze wpisz lokalnie `/pull`.

## Compact instructions
Zachowaj: cel zadania, zmienione pliki, uruchomione komendy, błędy z testów/buildu (dokładny tekst), decyzje, następny krok. Odrzuć: stare ścieżki eksploracji, powtórzone logi.
