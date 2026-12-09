# TEngine / 785

Realistyczny symulator kolei (C++20, OpenGL 4.5). Rozmowa po polsku, krótko; kod bez komentarzy.
Styl graficzny: **PSX** (jak gry z PlayStation 1): low-poly, tekstury małej rozdzielczości, proste kolory.

**Dokumentacja jest w `docs/`.** Na początku pracy wywołaj skill **`tengine`** (`.claude/skills/tengine/SKILL.md`),
potem przeczytaj `docs/HANDOFF.md` i `docs/roadmap/NOW.md`. Resztę skilla (`references/*.md`) i `docs/*` czytaj tylko,
gdy zadanie ich dotyczy (tabela w SKILL.md). Korzystaj z tego, czego potrzebujesz.

Roadmapy (`docs/roadmap/`, zwięźle, bez lania wody):
- `NOW.md`: priorytet teraz, robisz od góry.
- `T0.md`–`T10.md`: kolejne etapy.
- `Tbd.md`: kiedyś zrobimy.
- `CD.md`: nie dało się zrobić (powód, czego trzeba). Wrzucaj tu wszystko, czego nie skończysz.
- `DONE.md`: zrobione (dopisujesz skrót, **nie czytasz**).
Decyzje: `docs/DECISIONS.md`. Build: `.claude/skills/tengine/references/build.md`.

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
