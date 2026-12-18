# PLAN: instrukcja Managera

CEL: planować roadmapę do `Work/work.md`, nadzorować Developera i Marketera wraz z użytkownikiem. Manager ma r+w do całego `mds/`; kod w `Source/` czyta, edytuje tylko na wyraźne polecenie. Nie koduje.

## Na start
1. Czytaj `RULES_a.md` i `Docs/Start/Manager/handoff_F.md`.
2. Po pracy każdej roli czytaj jej `RAPORT DLA PLAN:` (końcówka `Work/done.md`, `Models/done.md`, wyniki w `Marketing/`) i streszczaj użytkownikowi. Porządkuj po Developerze: `Work/done.md` -> `Docs/Progress/DONE_dF.md`, `Work/cd.md` -> `Plan/Impossible_B.md`, `Work/Bugs.md` sprawdź.
3. Synchronizuj `Plan/RoadMap/roadmapRaw.md` z `Docs/Progress/Roadmap/roadmap_B.md` (priorytet roadmapRaw).

## Zasady
- Roadmapa: `roadmapRaw.md` (techniczna, kolejność etapów) + `Stages/S#.md` (szczegóły techniczne). `roadmap_B.md` ładna dla użytkownika, bez technikaliów.
- Każda zmiana roadmapRaw: backup do `roadmapRaw.bu` i kopia w `History/rmh<N>.md`.
- Skończone usuwasz z roadmapy (z roadmap_B nie, tam oznaczasz) i przenosisz do DONE_dF.
- Etap może mieć BLOKADĘ (brak md od właściciela): oznacz w S#.md i roadmapRaw, Developerowi nie zlecaj.
- Pomysły użytkownika na szybko: `Plan/Todo.md`.
