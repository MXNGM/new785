# Silniki `.785.eng`: czego brakuje (stan 2026-12-16)

Zrobione: format `.785.eng`, parser (`engine/dyn/src/engine_def.cpp`), wybór silnika w Nowej jeździe, zapis `v sm42%nazwa+silnika` w `.scn`, import bez silnika (`diesel.engineless`), trzy pliki w `Source/assets/mods/engines/`.

## Do zrobienia
1. **Paczki dźwięków silników.** Pole `sounds = <paczka>` to dziś tylko tekst, nic go nie czyta. Potrzeba: folder paczki (`sounds.txt` + pliki), import z `.mmd` lokomotywy w MaSzynie (tylko dźwięki: silnik per obroty, rozruch, stop, turbo, pompa oleju; bez parametrów), użycie paczki zamiast dźwięku lokomotywy po wybraniu silnika. Paczki z MaSzyny poza repo i release (RULES).
2. **Ostrzeżenie o niezgodności z przekładnią.** Porównanie obrotów, mocy i prądnicy silnika z pojazdem; ostrzeżenie (nie blokada) w Nowej jeździe i w raporcie.
3. **Wybór silnika w zaawansowanym launcherze** (dziś tylko Nowa jazda).
4. **Komunikat „brak silnika”** tylko w panelu silnika (`drawDieselPanel`); dodać też w kabinie 3D i przy starcie jazdy (pojazd `engineless` bez wybranego silnika).
5. **Testy jednostkowe** w `Source/tests`: parser `.785.eng` (błędy z numerem linii, nieznany klucz, brak `name`), `applyEngine`, `engineless` blokuje rozruch i `startDieselInstantly`, zapis i odczyt `%silnik` w `.scn`. `te_tests` buduje się i uruchamia tylko w Debug.
6. **Ręczne sprawdzenie w grze:** wybór silnika w oknie Nowej jazdy (combo pod wierszem pojazdu), start z silnikiem innym niż oryginalny, import z MaSzyny bez silnika.

## Dane (luki, bez zgadywania)
- `14D40 - ST44` i `2112SSF - SU45` mają tylko `diesel.max_rpm` jako `ASSUMPTION`. Brak: moc silnika, obroty znamionowe i jałowe, masa, układ cylindrów, skok (SU45), krzywa momentu, rozruch, temperatury. Źródło: DTR lub książka B. Pokropiński, "Lokomotywy spalinowe produkcji polskiej", WKŁ 2009. Karta: `Documentation/engines/silniki.md`.
- Brakujące klucze w `.785.eng` zostawiają wartości pojazdu, więc pełny silnik wymaga uzupełnienia pliku.
- `a8C22 - SM42`: brak w `.eng` kluczy wzbudzenia, `power_exponent`, `hyperbola_speed`, czuwaka, silników trakcyjnych i zbiornika paliwa (zostają z `.veh` pojazdu; decyzja, czy to część silnika, czy lokomotywy).

## Poza zakresem tego zlecenia (ImportBetterPlan)
Kontrolki generyczne, rdzeń elektryczny, EZT/SZT, reguły `[device]`.
