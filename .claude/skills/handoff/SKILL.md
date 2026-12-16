---
name: handoff
description: Zapisz stan pracy w mds/Docs/Start/Developer/handoff_DF.md przed /clear. Używaj tylko na wyraźne polecenie użytkownika (/handoff).
disable-model-invocation: true
---

# Handoff przed /clear

0. Upewnij się, że `mds/Work/done.md` ma wpis o zrobionej pracy.
1. Zaktualizuj `mds/Docs/Start/Developer/handoff_DF.md` przez Edit (fragmenty, nie przepisuj pliku). Sekcje stałe zostaw, odśwież datę i sekcję **„Stan bieżący”** (utwórz ją na końcu, jeśli brak).
2. W „Stan bieżący” zapisz, krótko i po polsku: cel zadania, zmienione pliki, uruchomione komendy i dokładne błędy z buildu/testów, podjęte decyzje (nowe też w `mds/Work/DECISIONS.md`), następny krok.
3. Nie commituj. Zakończ jedną linijką: „Handoff zapisany. Wpisz /clear — nowa sesja wczyta go sama.”
