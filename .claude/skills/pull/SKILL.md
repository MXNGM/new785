---
name: pull
description: Pobierz najnowszą wersję z GitHuba (main) i raz przeczytaj dokumenty projektu, żeby lokalna sesja znała stan z chmury. Używaj na polecenie /pull.
disable-model-invocation: true
---

# Pull + odczyt dokumentów

1. `git status --short`. Są niezacommitowane zmiany → pokaż listę i zapytaj, czy je odłożyć
   (`git stash`), zacommitować (`/commit`) czy przerwać. Nie nadpisuj ich sam.
2. `git fetch origin`, potem na bieżącej gałęzi `git pull --ff-only origin <gałąź>`; jeśli gałąź to nie
   `main`, dodatkowo pokaż, ile commitów `origin/main` jest przed nią (`git rev-list --count HEAD..origin/main`)
   i zapytaj, czy zmergować `main`. Bez `--force`, bez rebase. Błąd → pokaż dokładny tekst i zatrzymaj się.
3. Pokaż `git log --oneline -10` i krótko, co przyszło (pliki z `git diff --stat ORIG_HEAD..HEAD`, jeśli był pull).
4. Przeczytaj raz, w tej kolejności (pomiń brakujące, nie czytaj `build/` ani `third_party/`):
   - `CLAUDE.md`
   - skill `tengine` (`.claude/skills/tengine/SKILL.md`)
   - `docs/HANDOFF.md`
   - plik bieżącego etapu wskazany w HANDOFF (`docs/roadmap/M*.md`) i `docs/roadmap/M+.md`
   - końcówka `docs/DECISIONS.md` (ostatnie ~20 wierszy)
   - inne `.md`, które zmieniły się w tym pullu (`git diff --name-only ORIG_HEAD..HEAD -- '*.md'`)
5. Jeśli był pull (są nowe commity), zbuduj od razu, żeby `bar` startował bez czekania:
   `powershell -NoProfile -ExecutionPolicy Bypass -File bar.ps1 --no-run` w tle (`run_in_background`), przed
   czytaniem dokumentów. Jeśli `785.exe` działa, `bar.ps1` sam odmówi: powiedz, żeby go zamknąć. Błąd builda
   pokaż dokładnym tekstem. Pull bez nowych commitów: pomiń build (`bar` sam wykrywa zmiany).
6. Zakończ 3–5 linijkami po polsku: co nowego, bieżący etap, następny krok, wynik builda i komenda `bar`.
