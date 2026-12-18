# ImportBetterPlan: import wszystkich przycisków kabiny + dźwięków

Status 2026-12-16: **silniki `.785.eng` (krok 0) zlecone** w `Work/work.md` pkt 4. Reszta planu (kontrolki generyczne, dźwięki, rdzenie elektryczne) czeka na przejrzenie przez użytkownika. Szczegóły: `Plan/Stages/S3.2.md` pkt 1, `Plan/Stages/S3.1.md`, dźwięk: `Plan/Stages/S6.md`. Decyzja właściciela 2026-12-16: **importer ma brać tyle, ile się da** (zero ręcznej pracy per pojazd), dźwięki razem z tym.

## Wynik researchu (kod + `I:\MaSZyna\dynamic\pkp\sm42_v1\6d.mmd`)
- `.mmd` SM42 ma w sekcji kabiny ok. 90 kluczy (sterowniki, przełączniki, wskaźniki, lampki, dźwięki pozycji). Importer mapuje 40 (`e3d_import.cpp` ~679-689, stała tabela nazwa -> `kCtl*`). Reszta jest ignorowana.
- Ograniczenie techniczne: `kCtl*` to sztywny enum (`model785.hpp`, `kCtlCount = 48`, lampy od 32). Nowe przyciski wymagałyby nowego enuma na każdy z nich, stąd "przyciski bez systemu".
- `.mmd` już zawiera wszystko, czego trzeba do animacji: `nazwa_submodelu rot|mov <skala> <offset> <zakres>` i `soundinc/sounddec/soundN` per kontrolka (część już idzie do `sounds.txt` jako `ctl`/`ctlpos`).
- Niezmapowane w SM42 (przykład): `antislip_bt`, `brakeprofileg_sw`, `dimheadlights_sw`, `fuse_bt`, `maxcurrent_sw`, `radio_sw`, `radiocall3_sw`, `radiochannel_sw`, `radiostop_sw`, `radiovolume_sw`, `waterheater_sw`, `whistle_bt`, `scndctrl`, `manualbrake`, `shuntmodepower`, `clock`, `clock_seconds`, `hvcurrent1`, `hvoltage`, `oiltemp`, `water1temp`, lampki `i-malfunction`, `i-malfunctionb`, `i-radio`, `i-scnd1`.
- Dźwięki: import czyta dziś tylko część (`brake`, `engine`, `horn`, `tachoclock`, sprzęgi/węże, kontrolki `soundinc/dec/N`, sand, releaser, unbrake, emergencybrake, airsound). Nie czyta m.in.: `relay`, `pneumaticrelay`, `ignition`, `radiostop`, `rainsound`, `buzzer` (czuwak), `derail`, `curve`, `airsound2-5`, `tractionmotor`, `outernoise`, `slipperysound`, `switch`.

## Pomysł: generyczne kontrolki zamiast enuma
1. **Tablica kontrolek per pojazd** (nazwa -> indeks, rodzaj, ruch, skala, offset, dźwięki) zapisana w `.785m`/`.veh`; stały enum `kCtl*` zostaje jako "znane znaczenia" (gaz, hamulec, prędkościomierz...), reszta to kontrolki generyczne.
2. **Klasyfikacja po nazwie** (reguły ogólne, nie po pojeździe): `*_bt` = przycisk (chwilowy), `*_sw` = przełącznik (2 lub więcej pozycji), `i-*` = lampka, nazwy z `rot/mov` bez sufiksu = dźwignia lub wskazówka; rodzaj można nadpisać w `.veh`.
3. **Stan generycznej kontrolki w symulacji**: wartość per kontrolka w stanie pojazdu (zero alokacji, stała tablica), zmiana tylko komendą `SetCabControl(pojazd, id, wartość)` (multiplayer, zapis gry). Klik w kabinie działa na każdej, animacja i dźwięk `soundinc/sounddec/soundN` od razu.
4. **Logika opcjonalnie później**: kontrolka bez logiki zmienia tylko stan, animację i dźwięk (przycisk "wchodzi i klika"). Podpięcie do symulacji przez `[device]/[lamp]/[gauge]` w `.veh` (S3.2 pkt 1), po jednym urządzeniu naraz (radio, antislip, ogrzewanie wody, bezpieczniki, maxcurrent, brakeprofile).
5. **Wskaźniki generyczne**: `clock`, `hvoltage`, `oiltemp`, `water1temp` itd. dostają źródło z symulacji tam, gdzie wartość istnieje; reszta zostaje na zerze (ASSUMPTION: bez fałszywych wartości).
6. **Raport importu**: lista "zaimportowane / bez logiki / pominięte (powód)", żeby nic nie znikało po cichu.

## Dźwięki razem z importem
- Rozszerzyć `writeSoundList` o brakujące klucze z listy wyżej; zapis do `sounds.txt` (format w `loco_sound.hpp`), odtwarzanie w `loco_sound.cpp` tylko dla tych, które mają zdarzenie w grze (np. `ignition` przy starcie silnika, `relay`/`pneumaticrelay` przy zmianie hamulca, `buzzer` przy czuwaku, `radiostop`). Reszta zapisana, a odtwarzana później.
- Dźwięki kontrolek generycznych idą tą samą ścieżką (`ctl <nazwa>`), bo kontrolki mają teraz nazwy, nie enum.
- Dźwięki dalej tylko z własnego `.mmd` pojazdu (decyzja 2026-12-15). Per wariant (dziś tylko wariant domyślny): do zrobienia w tym kroku, jeśli tanie, inaczej S6.
- BLOKADA bez zmian: brak pliku `fuelpump` dla SM42/ST44; głośności (`loco_sound.cpp`) wymagają odsłuchu właściciela (ASSUMPTION).

## Kroki dla Developera (kolejność)
1. Format: tablica kontrolek w `.785m` (wersja v7, wczytywanie v6 bez zmian) + stan generyczny w pojeździe + komenda `SetCabControl` + zapis gry.
2. Importer: czytaj WSZYSTKIE klucze kabiny z `.mmd`, mapuj znane na `kCtl*`, resztę jako generyczne; raport.
3. Kabina: klik, hover (podświetlenie jest), animacja `animateCabControls` dla generycznych; panel F3 pokazuje je wszystkie.
4. Dźwięki: rozszerzony `writeSoundList` + odtwarzanie generycznych kontrolek + zdarzenia z listy.
5. Test: SM42, potem ST44 i 6Dg/EP07 tylko jako "importuje się, nie wywala" (logika elektryczna to S3.2 pkt 2).
6. Dokumentacja: `Docs/Program/modules/cab-and-sound/how_dF.md`, `assets-import/how_dF.md`, `E3D_IMPORT_dF.md`.

## Ryzyka i do ustalenia
- Zgodność wsteczna `.785m` v6 i istniejących `.veh` (wymagany import ponowny? ASSUMPTION: v6 czytane dalej).
- Nazwy submodeli różnią się między pojazdami (konwencje `_bt`, `_sw`, `i-` mogą nie być stałe): klasyfikator ma wypisywać niepewne do raportu.
- Czas importu rośnie (więcej kontrolek): zmierzyć (S3.1 pkt 4).
- Poza zakresem: napęd elektryczny, EZT, ekrany (S3.2 pkt 2-3); SM42 prądnica/SHP (BLOKADA DTR).

## Silnik i logika też jako mod (decyzja właściciela 2026-12-16)
- Pojazd to mod, a **jego napęd i urządzenia też**: silnik spalinowy, przekładnia, sprężarka, hamulec, ogrzewanie, radio itd. definiuje `.veh`/paczka moda, nie kod gry. Kod zna tylko **rodzaje bloków** (silnik, przekładnia, zbiornik, zawór, przełącznik, lampka, wskaźnik), a mod je łączy i nadaje parametry.
- Cel testowy: da się zrobić mod "UFO" z dowolną liczbą przełączników (nawet milion) i własną logiką, bez zmian w kodzie gry. Liczba kontrolek jest więc ograniczona danymi, nie enumem (zgodne z tablicą kontrolek z kroku 1).
- Silnik **sam wylicza** skutki ze stanu przełączników i parametrów z moda (reguły `[device]` z S3.2 pkt 1 kompilowane przy wczytaniu, w ticku zero alokacji). Nowy rodzaj bloku = nowy kod raz; nowy pojazd = tylko dane.
- Skutek dla kroków: kontrolki generyczne (krok 3 w sekcji pomysłu) są domyślnie podpinane do bloków z moda; brak bloku = tylko stan, animacja, dźwięk. Dźwięki też z moda (`sounds.txt` per pojazd), kod nie zna nazw dźwięków.
- Do ustalenia przy realizacji: format reguł (proste wyrażenia na sygnałach vs mały skrypt, S3.2 / mody etap 3 "skrypty" z Kiedyś), limit kosztu ticka dla pojazdów z ogromną liczbą kontrolek (tick <= 4 ms), walidacja modów (błąd z numerem linii).

## Architektura rdzeni (decyzje właściciela 2026-12-16)
- **Rdzeń per rodzina w C++, parametry w modzie.** Rodziny: spalinowa, elektryczna, (później) zespoły, (kiedyś) parowa. Mod wybiera rodzinę, podaje parametry (`.fiz`/`.veh`), kontrolki, dźwięki i połączenia. Każdy rdzeń ma swoją fizykę i własny zestaw bloków; wspólne: pneumatyka hamulca, mechanika (zawieszenie, zestawy), kontrolki generyczne i komendy.
- **UFO** (milion przełączników) = mod z własną rodziną "generyczną": sam stan, animacja, dźwięk i reguły `[device]`, bez fizyki trakcyjnej z rdzenia.
- **Kolejność:** (1) diesle teraz, (2) elektryki, (3) EZT i SZT, (4) parowozy kiedyś. Ten plan (kontrolki generyczne + dźwięki) robimy na dieslach (SM42, ST44), format ma być gotowy pod resztę.
- **Elektryka: pełne obwody** (węzły, prawo Ohma, oporniki z modelem cieplnym, silniki, awarie od przepaleń). Wymaga wspólnej reprezentacji grafu obwodu, więc kontrolki generyczne muszą móc być wejściem obwodu (styczniki, przełączniki) już teraz. Koszt ticka policzyć przed wejściem (tick <= 4 ms).
- **Zespoły EZT/SZT:** jeden pojazd z wieloma członami, jedna kabina i jedno sterowanie; człony mają własne silniki i urządzenia (S3.2 pkt 3). Format tablicy kontrolek ma pozwalać na urządzenia per człon.
- **Wymóg dla kroku 1 planu:** tablica kontrolek i stan generyczny nie zakładają diesla (identyfikatory per pojazd i per człon, bez enuma).

## Silniki jako osobne mody `.785.eng` (decyzja właściciela 2026-12-16)
- **Silnik = osobny mod** z rozszerzeniem `.785.eng` (np. `assets/mods/engines/a8C22-SM42.785.eng`). Nazwa wg wzoru `{nazwaSilnika} - {zJakiejLoki}`: `a8C22 - SM42`, `14D40 - ST44`, `2112SSF - SU45`.
- **Wybór w grze jak malowania:** w pojeździe (np. Stonka) wybiera się silnik z listy; domyślnie ten, który miała dana lokomotywa. Można włożyć dowolny silnik do dowolnej lokomotywy spalinowej (kompatybilność: rodzina spalinowa, moc/obroty w granicach przekładni i prądnicy, ostrzeżenie zamiast blokady).
- **Import z MaSzyny jest bez silnika.** Importer pomija silnik z `.fiz`/`.mmd` (parametry `Engine`/`Diesel`), zostawia tylko pojazd, kontrolki i dźwięki silnika jako sloty; silnik trzeba napisać i dodać jako `.785.eng` (ręcznie lub z karty `Docs/Documentation/engines/silniki.md`). Pojazd bez wybranego silnika: nie rusza, komunikat w kabinie i w raporcie importu.
- **Zawartość `.785.eng` (propozycja, ASSUMPTION):** nazwa, producent, suwy, cylindry, obroty jałowe/znamionowe/max, krzywa momentu lub mocy w funkcji obrotów, masa, bezwładność, zużycie paliwa, temperatura (woda, olej), próg rozruchu (prądnica jako rozrusznik, napięcie baterii), regulator (obroty/wzbudzenie), dymienie (wejście do dymu z S6), usterki, **zestaw dźwięków** (silnik per obroty, rozruch, stop, turbo) i **ścieżka dźwięku** nadpisująca dźwięk lokomotywy.
- **Rdzeń spalinowy w C++ czyta `.785.eng`** i łączy z przekładnią/prądnicą z pojazdu (`.veh`). Zmiana silnika zmienia moc, obroty, temperaturę, dym i dźwięk bez zmian w kodzie.
- **Pierwsze trzy silniki** (karta danych: `Docs/Documentation/engines/silniki.md`): a8C22 - SM42 (dane pełne z DTR), 14D40 - ST44 i 2112SSF - SU45 (dane z sieci niepełne, luki oznaczone, wartości `ASSUMPTION` do potwierdzenia przez właściciela).
- **Decyzje (2026-12-16):** (a) format **tekstowy** (jak `.veh`: czytelny, diffowalny, łatwy do pisania przez moderów; plik mały, binarny nie daje nic); parser z błędami z numerem linii. (b) **dźwięki = odwołanie do paczki dźwięków**, nie wbudowane w `.785.eng`: pole `sounds: <paczka>`; paczka to folder z `sounds.txt` i plikami. (c) wybór silnika zapisuje się per pojazd w składzie/scenariuszu. (d) walidacja zgodności z przekładnią: ostrzeżenie, nie blokada.
- **Dźwięki silników (decyzja właściciela):** paczki dźwięków silników powstają przez **import z MaSzyny** (pożyczone z jej `.mmd` danej lokomotywy: silnik per obroty, rozruch, stop, turbo, pompa oleju); np. paczka `14D40 - ST44` z `st44_v1`, `a8C22 - SM42` z `sm42_v1`. Importer silnika z `.mmd` bierze tylko dźwięki, bez parametrów fizycznych. Dla 2112SSF (SU45) paczka z `su45` w MaSzynie, jeśli jest; inaczej brak dźwięku (ASSUMPTION). Modele i dźwięki z MaSzyny dalej poza repo i release (RULES), czyli paczki dźwięków silników też.
- **Dane silników:** właściciel nie ma własnych. Brakujące liczby (moc, obroty, masa, układ) szukam w sieci i oznaczam `ASSUMPTION`; wartości domyślne ze źródeł (karta `silniki.md`), do korekty gdy właściciel zdobędzie DTR.
- **Kolejność kroków:** do kroków planu dodać nowy krok 0: format `.785.eng` + wczytywanie + wybór w grze + odcięcie silnika w imporcie; potem a8C22, potem pozostałe dwa.
