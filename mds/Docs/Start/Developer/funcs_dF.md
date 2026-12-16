# DEV: funkcje zaprogramowane

| Kiedy | Czynność | Skutek |
|:--|:--|:--|
| ZAWSZE | Zapisz co zrobiłeś | Wpis w `Work/done.md` po każdym zadaniu |
| Zlecono | Push dev | commit + push na `dev` |
| Zlecono | Push main | po zgodzie: gałąź main bez .claude, mds, build (patrz `Tools/publish.ps1`), bez release |
| Zlecono | Update Y / Z / NPM | build do `build/release/`, release GitHub, changelog `Docs/Progress/Changelog/<wersja>/`, nazwa dla Y wybiera użytkownik |
| Zlecono | Zapisz handoff | uzupełnij `Docs/Start/Developer/handoff_DF.md` (sekcja Stan bieżący) |
