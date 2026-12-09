# TEngine / 785

Realistyczny symulator kolei (C++20, OpenGL 4.5). Rozmowa po polsku, krótko; kod bez komentarzy.
Styl graficzny: **PSX** (jak gry z PlayStation 1): low-poly, tekstury małej rozdzielczości, proste kolory.

Zasady pracy, architektura i styl są w skillu **`tengine`** (`.claude/skills/tengine/SKILL.md`):
wywołaj go na początku pracy w tym repo. Potem przeczytaj `docs/HANDOFF.md` i `docs/ROADMAP.md`.
Inne dokumenty czytaj tylko, gdy zadanie ich dotyczy (tabela w SKILL.md).
Nowe decyzje dopisuj w `docs/DECISIONS.md` (nie w ROADMAP). Czego nie da się skończyć w etapie
(brak danych, materiałów, testu), dopisz do `docs/roadmap/M+.md`. Komendy buildu: `.claude/skills/tengine/references/build.md`
(jeśli go nie ma, są w SKILL.md).

Pracujesz na gałęzi **`dev`**: commituj i pushuj do `dev` sam. Do `main` (merge, push, PR) tylko za wyraźną zgodą właściciela.

Mów prosto, zwięźle i na temat. Po każdym skończonym kroku wklej komendę do odpalenia 785.exe
(np. `build\windows\bin\RelWithDebInfo\785.exe --station bedzin`).

Budowanie i start jednym poleceniem z katalogu głównego: `bar` (gra), `bar launcher`, `bar game --station czestochowa --editor`;
buduje tylko, gdy źródła są nowsze niż exe (`--rebuild`, `--debug`).

Po pracy w chmurze (gałęzie i PR na GitHubie) wpisz lokalnie `/pull`: pobiera `main` i raz czyta dokumenty.

Oszczędzaj kontekst: nie czytaj `build/`, `third_party/` ani całych dużych plików, używaj Grep i
zakresów linii. Przy zmianie tematu proponuj `/clear`; przed nim zapisz stan w `docs/HANDOFF.md`.

## Compact instructions
Przy kompaktowaniu zachowaj: cel zadania, zmienione pliki, uruchomione komendy, błędy z testów/buildu
(dokładny tekst), podjęte decyzje, następny krok. Odrzuć: stare ścieżki eksploracji, powtórzone logi.
