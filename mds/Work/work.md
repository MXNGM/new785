# work.md (dawne NOW): bieżące zadanie Developera

Zlecone przez użytkownika 2026-12-16. Kolejność: 1, 2, 3, potem 4. Punkty zrobione wcześniej (bug `.scn` bez składu, S1.1, ps: F11/edytor w oknie/import w wątku) Manager przeniósł do `DONE_dF.md`.

1. **Bugs.md (2 punkty):** generowanie mapy z OSM w generatorze nie działa (znaleźć przyczynę: odtworzyć, użyć logu błędu pobierania OSM dopisanego 2026-12-16; nie pobieraj ręcznie z overpass-api.de, ban IP, tylko generator w grze albo pliki w `assets/osm/`); przycisk Generuj zasłania komunikat błędu w panelu generatora. Po naprawie wyczyść `Bugs.md`.
2. **S3.0 Nowa jazda: malowanie i pociągi bez gracza** (`Plan/Stages/S3.0.md`, to samo co `ps.md` pkt 1-2): wybór malowania z `skins.txt` per pojazd przy stawianiu składu, zapis w składzie i scenariuszu (stare zapisy = domyślne); skład bez gracza (same stojące wagony, pojedyncza lokomotywa) stoi na hamulcu postojowym; gra i scenariusz działają bez składu gracza. Po zrobieniu usuń pkt 1-2 z `ps.md` (pkt 3, zrzuty na stronę, zostaje).
3. **S1.1 sprawdzenie ręczne** (Ząbkowice -> Zagłębie): build był OK, nie sprawdzone w grze. Sprawdź i wpisz wynik do `done.md`.
4. **Silniki spalinowe jako mody `.785.eng`** (krok 0 z `Plan/ImportBetterPlan.md`, sekcje "Silniki jako osobne mody" i "Architektura rdzeni"; dane `Docs/Documentation/engines/silniki.md`):
   - format tekstowy `.785.eng` (parser z błędami z numerem linii), katalog `assets/mods/engines/`, nazwy `{silnik} - {lokomotywa}`;
   - rdzeń spalinowy w C++ czyta `.785.eng` (obroty, krzywa momentu, masa, temperatury, rozruch, regulator, dymienie), dźwięki jako odwołanie `sounds: <paczka>`;
   - wybór silnika w grze jak malowania (w pojeździe, domyślnie oryginalny silnik lokomotywy; niezgodność z przekładnią = ostrzeżenie), zapis per pojazd;
   - import z MaSzyny **bez silnika** (silnik z `.fiz`/`.mmd` pomijany, pojazd bez silnika nie rusza + komunikat), paczki dźwięków silników importowane z `.mmd` lokomotywy (tylko dźwięki, bez parametrów);
   - trzy silniki: najpierw `a8C22 - SM42` (dane pełne), potem `14D40 - ST44` i `2112SSF - SU45` (dane niepełne, `ASSUMPTION`, nie zgaduj, luki zostaw oznaczone);
   - w tym zleceniu **nie** robimy kontrolek generycznych ani reszty ImportBetterPlan (czekają na przejrzenie planu).
