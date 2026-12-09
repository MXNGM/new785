# M9: SCS-1, integracja testowa ⬜

**Cel:** zdalny pulpit SCS-1 steruje ruchem w grze, zanim powstanie własne SRK (M10).
Protokół i notatki: `docs/SCS.md`.

- Gra jest serwerem TCP (port 7424), a pulpit SCS-1 łączy się jako klient.
- Potrzebne w kaflu: odcinki izolowane (kontrola niezajętości), nazwy zwrotnic i semaforów,
  proste semafory (świetlne, sygnały podstawowe) stawiane w edytorze.
- Przestawianie zwrotnic i semaforów z SCS idzie przez komendy, jak każda zmiana stanu.
- Meldunki do SCS: zajętość odcinków, położenie zwrotnic, sygnał na semaforze.
- Test na kaflu Będzin (z M5).
- Generatora pulpitów SCS nie robimy (decyzja właściciela).

## Gotowe, gdy
Dyżurny w SCS-1 przestawia zwrotnice i semafor, widzi zajętość, a maszynista w grze widzi
sygnał na semaforze.
