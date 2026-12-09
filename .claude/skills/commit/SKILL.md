---
name: commit
description: Zacommituj zmiany i wypchnij na GitHub (origin). Używaj tylko na wyraźne polecenie użytkownika (/commit).
disable-model-invocation: true
---

# Commit + push

0. Przed tym przejrzyj `docs/roadmap/` (NOW, T0–T10, Tbd, TbdAudio, CD): zrobione usuń i dopisz 1–3 linie do `DONE.md`.
1. `git status --short` i `git diff --stat`. Brak zmian → powiedz to i skończ.
2. Nie dodawaj sekretów, `build/`, `third_party/` ani plików binarnych/dużych. Stage'uj po nazwach plików, nie `git add -A`. Jeśli coś podejrzanego — zapytaj.
3. Commit: jedna linia po angielsku w trybie rozkazującym opisująca co się zmieniło (w stylu historii repo), z ewentualnym krótkim body. Na końcu linia atrybucji z system-reminder, jeśli jest.
4. `git push origin <bieżąca gałąź>`. Bez `--force`, bez `--no-verify`. Błąd (np. odrzucony push) → pokaż dokładny tekst i zatrzymaj się.
5. Zakończ jedną linijką: hash + gałąź + „wypchnięte”.
