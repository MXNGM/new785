# work.md (dawne NOW): bieżące zadanie Developera

Zlecone 2026-12-16 (tylko spalinówki; reszta rodzin: `Plan/Stages/S3.3.md`). Punkty z poprzedniego zlecenia (bugi generatora, S3.0, silniki `.785.eng` w wersji podstawowej) Manager przeniósł do `DONE_dF.md`. Otwarte po nich: `Bugs.md` (przyczyna pobierania OSM, potrzebny komunikat z gry od użytkownika) i S1.1 (sprawdzenie ręczne w grze, czeka na użytkownika): nie ruszaj.

## A. Dokończenie silników `.785.eng` (`Docs/other/missing_engine.md`, pkt 1-5)
1. **Paczki dźwięków silników:** pole `sounds = <paczka>` czytane; folder paczki (`sounds.txt` + pliki), import z `.mmd` lokomotywy MaSzyny (tylko dźwięki: silnik per obroty, rozruch, stop, turbo, pompa oleju; bez parametrów), po wyborze silnika paczka zastępuje dźwięk silnika lokomotywy. Paczki z MaSzyny poza repo i release (RULES). Silniki: `a8C22 - SM42` z `sm42_v1`, `14D40 - ST44` z `st44_v1`, `2112SSF - SU45` z `su45_v2` (jeśli ma dźwięki silnika; inaczej brak i adnotacja).
2. **Ostrzeżenie o niezgodności z przekładnią:** obroty, moc i prądnica silnika vs pojazd; ostrzeżenie (nie blokada) w Nowej jeździe i w raporcie.
3. **Wybór silnika w zaawansowanym launcherze** (dziś tylko Nowa jazda).
4. **Komunikat „brak silnika”** także w kabinie 3D i przy starcie jazdy (pojazd `engineless` bez wybranego silnika), nie tylko w `drawDieselPanel`.
5. **Testy jednostkowe** w `Source/tests` (`te_tests`, Debug): parser `.785.eng` (błędy z numerem linii, nieznany klucz, brak `name`), `applyEngine`, `engineless` blokuje rozruch i `startDieselInstantly`, zapis/odczyt `%silnik` w `.scn`.
- Dane: luki 14D40 i 2112SSF zostają `ASSUMPTION` (właściciel nie ma DTR), nie zgaduj. Decyzja Managera: w `a8C22 - SM42` zostają z lokomotywy (`.veh`) silniki trakcyjne, czuwak, zbiornik paliwa; `power_exponent` należy do silnika, wzbudzenie i `hyperbola_speed` do prądnicy (B).

## B. S3.3 dla spalinówek: komponenty wymienne i pneumatyka (`Plan/Stages/S3.3.md`)
1. **Szablon spalinowy:** stałe rodziny + sloty wymienne (silnik zrobiony, prądnica, skrzynia biegów, jeśli pojazd je ma); komponenty jako pliki modów (jak `.785.eng`, np. `.785.gen`, `.785.gbx`: nazwy rozszerzeń proponuje Developer i wpisuje do dokumentacji), katalogi w `assets/mods/`, nazwy `{element} - {lokomotywa}`, wybór per pojazd jak malowanie i silnik, zapis w `.scn`, ostrzeżenie zamiast blokady.
2. Wydziel prądnicę (LSPa-740 w SM42) i skrzynię biegów (jeśli pojazd ma; dla SM42 przekładnia elektryczna: sprawdź `tabor-dane/sm42.md`, nie zgaduj) z `.veh` do komponentów, przenosząc wartości bez zmiany zachowania (wynik jazdy SM42 ma być ten sam).
3. **Pneumatyka lokomotyw spalinowych (suwaki w grze, np. panel pojazdu):** klocki (zużycie 0-100 %), cylinder hamulcowy (szczelność), PG (szczelność), ZG i ZP (szczelność i pojemność). Szczelność 100 %-90 %: ucieczka na sekundę = 100 % - szczelność (zakres z polecenia właściciela, ASSUMPTION). Pojemność ZG 200-2000 l, ZP 20-300 l (ASSUMPTION; SM42: ZG 800 l, ZP 130 l). Wpływ na symulację: zużycie klocków zmniejsza siłę hamowania, nieszczelność zwiększa pracę sprężarki i spadek ciśnienia, pojemność zmienia czas napełniania. Wartości zapisywane w pojeździe/składzie.
4. Wagony i pozostałe rodziny nie wchodzą w to zlecenie (zostają w `S3.3.md`).
5. Dokumentacja: `Docs/Program/modules/*/how_dF.md`, nowe formaty w `Docs/Documentation/formats`.
6. Po wszystkim wpis do `done.md`; pytania o dane/ASSUMPTION zbieraj i zgłoś jednym blokiem.
