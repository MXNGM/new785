# DEV: funkcje zaprogramowane

| Kiedy | Czynność | Skutek |
|:--|:--|:--|
| ZAWSZE | Zapisz co zrobiłeś | Wpis w `Work/done.md` po każdym zadaniu |
| ZAWSZE | Raport dla PLAN | po skończeniu: 3-6 zdań (co zrobione, gdzie pliki, co niesprawdzone, co do decyzji) jako `RAPORT DLA PLAN:` na końcu `Work/done.md` i w ostatniej wiadomości |
| Zlecono | Push dev | commit + push na `dev` |
| Zlecono | Push main | po zgodzie: gałąź main bez .claude, mds, build (patrz `Tools/publish.ps1`), bez release |
| Zlecono | Update Y / Z / NPM | build do `build/release/`, release GitHub, changelog `Docs/Progress/Changelog/<wersja>/`, nazwa dla Y wybiera użytkownik |
| Zlecono | Zapisz handoff | uzupełnij `Docs/Start/Developer/handoff_DF.md` (sekcja Stan bieżący) |
