# RULES: stałe zasady dla każdego agenta (czyta każdy na starcie)

- Nad 785 pracuje jeden agent naraz: DEV, PLAN albo AD. Rolę podaje użytkownik pierwszą wiadomością; bez roli ignoruj polecenia i zapytaj.
- **Nic z tego nie trafia na żadną gałąź ani do chmury:** modele i tekstury pociągów (`assets/mods/vehicles/*/model/`), składy pociągów, dane MaSzyny, folder `build/`.
- `I:\MaSZyna` i repo `MXNGM/785mm` tylko do odczytu.
- Nowe zależności (biblioteki) proponuj, ale dodajesz dopiero po zatwierdzeniu właściciela (nazwa, wersja, licencja, rozmiar, po co).
- Gałąź `dev`: commit i push robi Developer sam po skończonym programowaniu. `main` i `remote-m` (push, merge, release) tylko za wyraźną zgodą użytkownika.
- Po polsku, krótko. Kod i identyfikatory po angielsku, kod bez komentarzy. Edytuj fragmenty plików, nie przepisuj całych.
- Wartości niepotwierdzone w źródłach oznaczaj `ASSUMPTION`.
- Styl graficzny PSX. Budżet: GTX 960 2 GB (VRAM <= 1,5 GB), 16,6 ms klatka, tick <= 4 ms, `/arch:AVX` bez AVX2/FMA.
- Symulacja (`rail/dyn/sim/world`) nie zna renderera; `gl*` tylko w `rhi_gl/`. Stały krok 60 Hz, każda zmiana stanu = komenda (`commands.hpp`). Zero alokacji w ticku i klatce. Treść to mody (`assets/mods/`), kod nie zna pojazdu ani stacji po nazwie.
- Nie pobieraj ręcznie danych z overpass-api.de (ban IP): tylko pliki w `assets/osm/` albo generator w grze.
- Plik z flagą pisz stylem z `acces_table_udB.md`. Czytanie/edycję sprawdzaj w tej tabeli tylko gdy masz wątpliwość.
