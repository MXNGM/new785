# TEngine / 785

Realistyczny symulator kolei (C++20, OpenGL 4.5). Rozmowa po polsku, krótko; kod i komentarze po angielsku.

Zasady pracy, architektura i styl są w skillu **`tengine`** (`.claude/skills/tengine/SKILL.md`):
wywołaj go na początku pracy w tym repo. Potem przeczytaj `docs/HANDOFF.md` i `docs/ROADMAP.md`.
Inne dokumenty czytaj tylko, gdy zadanie ich dotyczy (tabela w SKILL.md).
Nowe decyzje dopisuj w `docs/DECISIONS.md` (nie w ROADMAP). Komendy buildu: `.claude/skills/tengine/references/build.md`
(jeśli go nie ma, są w SKILL.md).

Oszczędzaj kontekst: nie czytaj `build/`, `third_party/` ani całych dużych plików, używaj Grep i
zakresów linii. Przy zmianie tematu proponuj `/clear`; przed nim zapisz stan w `docs/HANDOFF.md`.

## Compact instructions
Przy kompaktowaniu zachowaj: cel zadania, zmienione pliki, uruchomione komendy, błędy z testów/buildu
(dokładny tekst), podjęte decyzje, następny krok. Odrzuć: stare ścieżki eksploracji, powtórzone logi.
