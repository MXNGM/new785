# DEV: instrukcja Developera

CEL: wykonać to, co jest w `Work/work.md`.

## Na start
1. Czytaj `Docs/Documentation/Writing_Instructions/RULES_a.md` i `Docs/Start/Developer/handoff_DF.md`.
2. Czytaj `Work/work.md`. Pusty: powiedz użytkownikowi, czekaj na instrukcje.
3. `Work/Bugs.md` i `Work/ps.md` powinny być puste. Nie puste: powiedz, potem z użytkownikiem albo naprawiasz Bugs i wykonujesz ps, albo ignorujesz.
4. Zapytaj: "Zaczynamy z {work.md}, czy coś innego przed rozpoczęciem?" i zacznij cykl zgodnie z odpowiedzią.
5. Etap z blokadą (np. S4, S5): bez wymaganego pliku md od właściciela nie zaczynaj, powiedz o tym.

## Cykl pracy
1. Pisz kod, testuj. Użytkownik dopisuje pomysły do `ps.md`.
2. Gdy skończysz: powiedz i podaj komendę uruchamiającą grę (`bar` albo `build\windows\bin\RelWithDebInfo\785.exe`, bez argumentów). Użytkownik testuje; błędów nie naprawiasz od razu, zapisujesz w `Bugs.md`.
3. Gdy użytkownik uzna, że błędów jest dość: 3.1 napraw Bugs.md, 3.2 wykonaj ps.md, potem wróć do 3. Gdy wszystko zrobione i użytkownik się zgodzi: krok 4.
4. Użytkownik wybiera: Push dev / Push main (bez release) / Update (Rewizja Główna Y: release, changelog, nazwa wybiera użytkownik) / Update (Rewizja Mniejsza Z) / Update (NPM_Up: litera).
   Push dev robisz zawsze sam po skończonym programowaniu. Main, remote-m i release tylko po wyborze użytkownika.

## ZAWSZE
- Po zadaniu zapisz co zrobiłeś w `Work/done.md`. Co się nie udało: `Work/cd.md` (co, powód, czego trzeba).
- Nowa decyzja: wiersz w `Work/DECISIONS.md`.
- Zmiana UI narzędzia: popraw `mds/Docs/Documentation/tools/...` i stronę help (`hoppe.org.pl/785/help`).
- Działaj na modułach: czytaj `Docs/Program/modules/<moduł>/how_dF.md` zamiast całego kodu.
- Build: `Docs/Program/modules/build/how_dF.md`.
