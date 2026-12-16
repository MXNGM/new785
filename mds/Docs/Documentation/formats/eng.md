# Komponenty spalinowe: `.785.eng`, `.785.gen`, `.785.gbx` (2026-12-16)

Tekstowe `klucz = wartosc`, `#` komentarz, folder `assets/mods/engines/`, nazwa pliku i pola `name` wg wzoru `{element} - {lokomotywa}`.

| Plik | Klucze | Uwagi |
|:--|:--|:--|
| `.785.eng` silnik | `name`, `maker`, `sounds`, `diesel.*` silnika (obroty, rozruch, olej, paliwo, temperatury, `power_exponent`) | `sounds` = folder paczki dzwiekow w tym samym katalogu (`sounds.txt` + `sounds/`), zastepuje `engine`, `engine_stop`, `turbo` lokomotywy |
| `.785.gen` pradnica | `name`, `maker`, `diesel.excitation_up_s`, `diesel.excitation_down_s`, `diesel.hyperbola_speed_ms` | |
| `.785.gbx` skrzynia | `name`, `maker` | zadnych parametrow symulacji jeszcze nie ma (SM42, ST44, SU45 maja przekladnie elektryczna) |

Nieznany klucz lub klucz z innego rodzaju pliku: blad z numerem linii. Brakujace klucze zostawiaja wartosci pojazdu. Wybor per pojazd w Nowej jezdzie (zakladka Napęd), zapis w `.scn`: `%silnik`, `&pradnica`, `*skrzynia` (spacje jako `+`). Brak wyboru = oryginalne wartosci z `.veh`. Pojazd z `diesel.engineless = 1` (import z MaSzyny) nie wystartuje bez silnika. Niezgodnosc obrotow silnika z pojazdem: ostrzezenie, nie blokada.

## Klucze `info.*` i ostrzeżenia prądnicy
Klucze `info.*` (moc, masa, układ, obroty znamionowe, napięcie, prąd) to dane opisowe bez wpływu na symulację; trzymane do edytora i ostrzeżeń. `generatorWarning`: obroty znamionowe prądnicy (`info.rated_rpm`) różne od obrotów silnika o ponad 10 %, moc prądnicy (`info.power_kw`) poniżej 80 % lub powyżej 130 % mocy silnika. Ostrzeżenie, nie blokada. Skrzynia `.gbx`: żaden pojazd w grze jej nie ma (SM42, ST44, SU45 mają przekładnię elektryczną, prądnica + silniki trakcyjne), więc nie ma parametrów symulacji (przełożenia, sprawność): dodać dopiero przy pierwszym pojeździe z przekładnią mechaniczną lub hydrauliczną, nie zgadujemy danych.
