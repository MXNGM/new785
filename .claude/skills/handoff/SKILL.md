---
name: handoff
description: Zapisz stan pracy w docs/HANDOFF.md przed /clear. Używaj tylko na wyraźne polecenie użytkownika (/handoff).
disable-model-invocation: true
---

# Handoff przed /clear

0. Przed tym przejrzyj `docs/roadmap/` (NOW, T0–T10, Tbd, TbdAudio, CD): zrobione usuń i dopisz 1–3 linie do `DONE.md`.
1. Zaktualizuj `docs/HANDOFF.md` przez Edit (fragmenty, nie przepisuj pliku). Sekcje stałe zostaw, odśwież datę i sekcję **„Stan bieżący”** (utwórz ją na końcu, jeśli brak).
2. W „Stan bieżący” zapisz, krótko i po polsku: cel zadania, zmienione pliki, uruchomione komendy i dokładne błędy z buildu/testów, podjęte decyzje (nowe też w `docs/DECISIONS.md`), następny krok.
3. Nie commituj. Zakończ jedną linijką: „Handoff zapisany. Wpisz /clear — nowa sesja wczyta go sama.”
