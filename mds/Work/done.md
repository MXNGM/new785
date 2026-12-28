# done.md

## 2026-12-18 Szybszy import E3D (S3.1 pkt 4)
Kompresja PS1 przeniesiona z Pythona do C++ (`ps1.cpp`): decymacja QEM + wygładzone normalne, tekstury (mip źródła, Lanczos, paleta 256, alfa 4 bity), wszystko równolegle (części modelu, tekstury, warianty, malowania, dźwięki). Bez nowych bibliotek.

Czasy (cały folder z `I:\MaSZyna`, RelWithDebInfo, 12 rdzeni):

| Pojazd | Przed (Python + import) | Po (C++) |
|---|---|---|
| SM42 (9 modeli, 44 malowania) | 28 s + 16 s = 44 s | 5,4 s |
| ST44 (3 modele, 19 malowań) | 31 s + 4,8 s = 36 s | 7,7 s |
| 430wa_v2 (EZT) | 43,5 s + 0,8 s = 44 s | 2,7 s |
| EP07 | 85 s Python (odrzucony: elektrowóz) | nie dotyczy |

Wynik: SM42 model.785m 1,82 MB (Python 1,88 MB), tex 38 MB i skins 59 MB (bez różnicy), PSNR tekstur względem wersji Pythona zwykle > 30 dB (różnice z palety).
Panel: Styl PS1 woła C++ bezpośrednio. Do sprawdzenia przez użytkownika: wygląd w grze (SM42, ST44) i import z panelu.

## 2026-12-18 S3.5 Nowa jazda: pierwsza wersja GUI (do oceny wyglądu)
Przebudowa `new_journey.cpp/.hpp`: pełny ekran, trzy kroki z paskiem postępu (Dokąd / Czym / Jak), nagłówek i stopka w stylu plakatu, animacje wejścia (fade + przesuw, kolejne wiersze po kolei), skala od 1280x720 do 4K, Esc = krok wstecz, Enter = Dalej, strzałki w górę/dół na liście stacji.
- Dokąd: lista stacji/światów z wyszukiwarką i miniaturą obrysu torów (ładowana stopniowo), duża mapa stacji ze statystykami.
- Czym: pasek składu z kafelkami (sylwetka modelu, numer/malowanie na kafelku z listą, × usuwa, przeciągnięcie zmienia kolejność), biblioteka z filtrem lokomotywy/wagony. Malowanie jest teraz per pojazd w składzie.
- Jak: mapa z kliknięciem toru, Obróć (R), Ustaw automatycznie, W kabinie / Z zewnątrz, Bez gracza, Jedź w stopce. `.scn` i `last.scn` bez zmian.
- Miniatury: sylwetki z bocznego rzutu modelu `.785m` liczone w tle w pamięci (bez cache na dysku, do dodania po ocenie). Pliki: `--menu --journey-step N --window WxH --screenshot plik.png`.
Zrzuty: `mds/Work/shots/j{0,1,2}_{1280x720,1920x1080}.png` (lokalnie, poza gitem). W repo są tylko SM42 i wm15, więc w kroku „Czym” brak wagonów.

## S1.2 generator: klasy budynków i obiekty (2026-12-18)
- `Source/assets/mods/buildings/classes.txt`: klasy z pliku (`klasa wysokość auto|flat tag=wartości`), pierwsza pasująca wygrywa; generator nie zna klas w kodzie (`GeneratorInput::buildingClasses`, panel i `stationgen --classes`). Jawne `height`/`building:levels` mają pierwszeństwo, `flat` wyłącza dach dwuspadowy.
- `buildObjects`: `man_made=chimney/silo/storage_tank/water_tower` (węzły i zamknięte drogi) -> `prop c_chimney/c_silo/c_tank`; na `landuse=industrial` kontenery, zbiorniki, silosy (siatka 30 m, seed, odstępy od torów, dróg i budynków, max 80).
- `prop_visuals.cpp`: propy szukane też w paczkach typu `model/` (ps2_industry).
- Format `.stn` bez zmian (wstecznie zgodny). Test `generator: building classes file...` (Debug) przechodzi. test1-4: c_props 89/85/135/108.
- Nie zrobione (brak czasu/danych): paczek CC0 (Kenney, PSX Industrial, Elegant Crow) NIE ma w Downloads, nie importowano nic z Downloads; relacje wielokątne z dziurami, `roof:colour`/`building:colour`, elewacje modułowe, punkty `power=`/lampy, terenowe materiały landuse/leisure, `points.txt`/`facades.txt`, dokumentacja `formats/stn.md`, zrzuty przed/po.

## B: Bugs.md (2026-12-18)
- Pkt 1 (OSM): ban IP Overpass potwierdzony przez właściciela, nie błąd kodu; komunikat o banie jest w grze.
- Pkt 2 (beżowy klocek): naprawione wcześniej (paski złącza ukryte w świecie).
- Pkt 3 (dźwięk w "Bez gracza"): właściciel potwierdził, że dźwięk jest; to nie błąd, bez zmian w kodzie.
- `Bugs.md` wyczyszczony.

## S1.2: modele c_* od MODEL podpięte (2026-12-18)
- Generator stawia z OSM: `c_chimney/silo/tank/water_tower/mast/crane`, `c_power_tower/pole/transformer`, `c_street_lamp` (latarnie i słupy max 200, odstęp 12 m) oraz kontenery/zbiorniki/silosy na `landuse=industrial`. test2-4 mają m.in. wieże ciśnień, kominy (do 40), transformatory.
- Gra znajduje propy w paczkach `prop/` i `model/` (ps2_buildings, ps2_industry). Zrzut stacji z propami: modele wczytane bez ostrzeżeń.
- NIE zrobione (wymaga kodu loadera): skalowanie części `shaft` wg `points.txt` (wysokość/średnica z OSM), druga tekstura `_shaft.dds` na jeden glb (shaft dziś bez własnej tekstury, do sprawdzenia wyglądu), elewacje modułowe `facades.txt`, dachy `roofs.txt`, elementy dachów, semafory `ps2_rail`.

## S1.2: skalowanie modeli punktowych (2026-12-19)
- `prop` w `.stn` ma opcjonalne `<wysokość> <średnica>` (parser, zapis, generator z tagów OSM `height`/`diameter`); wstecznie zgodne, test `station file: prop with optional height and diameter`, Debug 95/95.
- `Renderer::loadModel(path, ModelScale*)`: rozciąga część z materiałem `*_shaft` w Y (min/max z `points.txt`), przesuwa `top`, skaluje XZ, przelicza V shaftu; `PropVisuals` buduje warianty (cache po nazwie, wysokości i skali). Druga tekstura `_shaft.dds` działa (osobny materiał w glb).
- Zrzut: komin z OSM (height=200) ma ok. 57 m, limit rozciągnięcia 2x z `points.txt` (MODEL może podnieść max dla komina/masztu).
- Dokumentacja `formats/stn.md`: sekcje prop i klasy budynków.
- Buildy i testy z niskim priorytetem (Idle, /m:2).

## S1.2: elewacje i dachy wg klasy budynku (2026-12-19)
- `.stn`: `bld.<klasa>` i `house.<klasa>` (np. `bld.industrial 9 ...`); bez klasy = stary wygląd. `Building::cls`, parser, zapis, generator wpisuje klasę z `classes.txt`. Testy: `station file: building class suffix`.
- Renderer (`scenery_visuals.cpp`): tablice klas z `tiling_texture/facades.txt` (atlas `c_facade_<klasa>` 4x3 komórki, 4 x 3 m) i dachów z `roofs.txt`; ściany dzielone na przęsła co 4 m z kolumną wybieraną z hasza (parter wiersz 0, piętra wiersz 1, wąskie przęsła pełna ściana), dachy dwuspadowe: tiles_red/tiles_brown/slate, płaskie: flat_tar/flat_gravel/metal_grey. Trzy ścieżki (sync, streaming chunków, far LOD) obsługują klasy; kind chunków 20+klasa (ściany), 40+rodzaj (dachy).
- Zrzuty Zawiercie: bloki z balkonami, domy z czerwonym dachem, hala przemysłowa z pasmami okien.
- Testy Debug: 95/96. Jedyna porażka to `generated stations`: brak `Source/assets/mods/stations/wroclaw_glowny.stn` (plik usunięty z dysku przez kogoś, nie z mojej zmiany; test.cpp wymienia go na liście).
- Pliki `test1-4` (osm, stn, maps) zniknęły z dysku; testy generatora robiłem na `zawiercie`.

## S1.3 dane OSM: E0-E3 (2026-12-26)
- E0 (`generator_panel.cpp`, `startFetch`): serwery `overpass.private.coffee`, `maps.mail.ru`, `overpass-api.de` (bez zdublowanego kumi), przed żądaniem `/api/status` (serwery bez wolnych miejsc na koniec), 3 próby z przerwą 3 s i 9 s tylko przy 5xx/timeoucie, 403/406/429 i inne 4xx bez ponawiania, komunikat z kodem każdego serwera i radą "użyj pliku". Cache: istniejący plik `assets/osm/<nazwa>.json` (`dataCovers`), jedno żądanie na stację.
- E1: `engine/osm/src/pbf.cpp` + `te/osm/pbf.hpp`: czytnik `.osm.pbf` bez nowych bibliotek (blob zlib przez `inflateZlib` w `gzip.cpp`, DenseNodes/Way/Relation). 3 przebiegi (wycinek + członkowie relacji spoza ramki + brakujące węzły), ramka ten sam `osmBoxes` co `overpassQuery`, wynik zapisywany jako JSON Overpass (`formatOverpassJson`) do `assets/osm/<nazwa>.json`. Test `pbf: dense nodes, ways, relations...` na syntetycznym pliku PBF (Debug, przechodzi).
- E2: panel generatora: sekcja "Dane OSM" (Plik OSM / Internet), dialog wyboru pliku, ścieżka i wybór w `assets/osm/source.txt`, pasek postępu czytania.
- E3: napis "© współtwórcy OpenStreetMap, ODbL" w Narzędziach (menu) i w generatorze; instrukcja `Docs/Documentation/tools/osm_data/main_dF.md` (Geofabrik); `assets/osm/README.md`.
- Usunięte zdjęcia Esri: `TileSource::Satellite`, przełącznik "Satelita", URL arcgisonline, cache `assets/osm/tiles/satellite`.
- Test `generated stations`: zamiast nieistniejącego `wroclaw_glowny.stn` sprawdza `zawiercie.stn`.
- Nie sprawdzone: czytnik na prawdziwym ekstrakcie Geofabrik (brak pliku, nic nie pobierałem), ani porównanie PBF z JSON na bedzin/dabrowa/zawiercie. GUI generatora nie oglądane w grze.

RAPORT DLA PLAN:
Punkt 0 (S1.3) zrobiony poza walidacją na prawdziwych danych: Overpass ma teraz sensowną kolejkę serwerów z backoffem, a generator potrafi czytać lokalny `.osm.pbf` (własny czytnik bez nowych bibliotek, testowany na syntetycznym pliku). Satelita Esri usunięta, podpis ODbL widoczny w menu Narzędzia i w generatorze, instrukcja w `Docs/Documentation/tools/osm_data`. Czytnik nie był sprawdzony na prawdziwym ekstrakcie Geofabrik, bo nic nie pobierałem; potrzebny plik od właściciela, żeby porównać wynik z istniejącym JSON. Dalej S3.6 (punkt 0b).

## S3.6 Kabina z danych: warstwa 1-2 (2026-12-26)
- Format: `.785m` v7 (v1-v6 czytane): `kCtlGeneric = 64`, 64 kontrolek generycznych na pojazd, tablica `Model785::cabControls` (nazwa + rodzaj: przycisk/przełącznik/lampka/wskaźnik/dźwignia). Opis w `Docs/Documentation/formats/785m.md` (plik był pusty).
- Symulacja: `TrainVehicle::cabExtra[64]`, komenda `CabControlCommand` (`commands.hpp`, `demo_sim.cpp`), zero alokacji. Kabina: klik przełącza (przełącznik/dźwignia) albo trzyma (przycisk), animacja jak dotąd; generyczne wskaźniki i lampki nie są wybierane myszą.
- Importer E3D: wszystkie klucze kabiny z `.mmd` bez wbudowanego znaczenia stają się kontrolkami generycznymi; po przekroczeniu 64 wpis do raportu importu. Test: import SU46 (`303d.mmd`) daje `motorblowersfront_sw` i `trainheating_sw` (przechodzi); test round trip v7.
- Testy Debug 99/99. Nie zrobione: urządzenia (dmuchawy, ogrzewanie, antislip, maxcurrent), reguły rozruchu w danych, rozszerzenie `writeSoundList` i dźwięki kontrolek generycznych, panel F3 tylko z kontrolkami pojazdu, re-import SU46 do `assets/mods/vehicles/su46/model` (nie nadpisywałem lokalnych modeli), sprawdzenie w grze.

RAPORT DLA PLAN:
S3.6 zrobiona w części: każdy pojazd importowany z MaSzyny ma teraz własną tablicę kontrolek kabiny (format `.785m` v7), każda z nich da się kliknąć, ma stan w symulacji (komenda, bez alokacji) i animację; test na SU46 potwierdza dmuchawy i ogrzewanie. Stare pojazdy działają jak przed zmianą. Brakuje warstwy urządzeń i reguł rozruchu (dmuchawy, ogrzewanie, antislip) oraz dźwięków nowych kontrolek, bo te wymagają warunków rozruchu z DTR, których nie mam: do ustalenia zgłaszam: (1) warunki startu SU46/SM42, (2) czy re-importować lokalny model SU46 teraz. Niczego nie sprawdzałem w uruchomionej grze.

## S3.6 dokończenie: urządzenia, rozruch, re-import SU46, dźwięki (2026-12-26)
- `.veh`: linie `device = typ kontrolka [lamp=] [needs=battery,running] [minrpm=]` (`DeviceDef` w `vehicle_def.hpp`, parser i zapis w `vehicle_io.cpp`), dokumentacja w `formats/veh.md`. Wiązanie po nazwie z tablicą kontrolek modelu przy wczytaniu kabiny (`DemoSim::bindCabControls`, wywołane w `app.cpp`), ocena w `train.cpp::stepDevices` przed `stepDiesel`.
- Klocki: `blower` (`DieselState::motorBlowers`; bez działających dmuchaw silniki trakcyjne grzeją się 1,5x, ASSUMPTION), `heating` (stan i lampka, bez poboru mocy). SM42 bez urządzeń jeździ jak przed zmianami (testy dyn przechodzą bez zmian).
- SU46: `su46.veh` ma 2 dmuchawy (przód, tył; wymagają baterii i pracy silnika, ręczne wg `.fiz` `MotorBlowersStart=Manual`) i ogrzewanie (`minrpm=696` z `HGeneratorMinRPM`). Warunki to `ASSUMPTION` do czasu DTR. `su46.veh` jest nieśledzony w gicie (cały folder `su46` jest właściciela), więc nie commitowany.
- Re-import SU46: nowe `model.785m`, `303d2/4/5/6.785m` (v7, kontrolki generyczne) i `sounds.txt` (120 linii zamiast 104: dźwięki kontrolek generycznych `ctl 64..`); tekstury, skiny, dźwięki bez zmian. Kopia starego modelu: `%TEMP%\claude\...\scratchpad\su46_model_backup` (tymczasowa).
- `writeSoundList`: kontrolki generyczne dostają `ctl`/`ctlpos` o id `kCtlGeneric + indeks` (ten sam porządek co tablica modelu).
- Testy: `devices: .veh lines round trip and motor blowers change the motor heating`, SU46 sprawdza też dźwięki generyczne w `sounds.txt`. Debug 100/100. Gra startuje ze stacją i SU46 (zrzut bez kabiny).
- Nie zrobione: pobór mocy przez ogrzewanie, antislip/maxcurrent/profil hamulca jako klocki, dodatkowe dźwięki pojazdu (`relay`, `buzzer`, `airsound2-5`), panel F3 tylko z kontrolkami pojazdu, oglądanie kabiny SU46 w grze (klik w dmuchawy, lampki).

RAPORT DLA PLAN:
S3.6 dokończone w zakresie możliwym bez DTR: SU46 ma własne przełączniki dmuchaw i ogrzewania w kabinie (po re-imporcie lokalnego modelu), dmuchawy realnie wpływają na grzanie silników trakcyjnych, a lampki i dźwięki tych kontrolek działają z danych; SM42 bez zmian. Warunki rozruchu wzięte z `.fiz` i oznaczone ASSUMPTION. Brakuje poboru mocy przez ogrzewanie, klocków antislip/maxcurrent/profil hamulca i dodatkowych dźwięków pojazdu. Kabiny SU46 w uruchomionej grze nie oglądałem.

## S3.6 klocki urządzeń i dźwięki (2026-12-27)
- `device` ma opcje `scale=` i `power_kw=`; typy `antislip`, `maxcurrent`, `brakeprofile`, `heating` (pobór mocy, gdy skład ma >1 pojazd) w `train.cpp::stepDevices`; pola `antislip`, `forceLimit`, `brakeScale`, `auxPower` w `TrainVehicle`. Wartości `ASSUMPTION` (opis w `formats/veh.md`).
- SU46 lokalnie: ogrzewanie `power_kw=440` (`HeatingP`), profile hamulca G 0,85 / R 1,15. Antislip pominięty, bo przycisk jest w `.mmd` zakomentowany.
- Dźwięki: `ignition` (raz po starcie silnika) i `buzzer` (pętla przy ostrzeżeniu czuwaka) w importerze, `loco_sound` i lokalnym `sounds.txt` SU46. Bez zmian: `relay`, `pneumaticrelay`, `radiostop`, `airsound4-5`: symulacja nie ma zdarzeń, do których by pasowały.
- F3: panel silnika ma wiersz "Pojazd" z przełącznikami i przyciskami kontrolek generycznych modelu kabiny.
- Test "devices: antislip holds the grip, current limit, brake profile and heating power"; wynik Debug 101/101. Build RelWithDebInfo gry i edytora OK. Kabiny SU46 w uruchomionej grze nadal nie oglądałem.

RAPORT DLA PLAN:
Dopisane brakujące klocki S3.6: antislip, ogranicznik prądu, profil hamulca, pobór mocy ogrzewania (wartości ASSUMPTION), dźwięki zapłonu i czuwaka oraz wiersz kontrolek pojazdu w panelu F3. Przekaźniki i `airsound4-5` czekają na zdarzenia w symulacji. Prawdziwe warunki rozruchu SU46/SM42 nadal wymagają DTR.

## S3.6 dźwięki pojazdu: przekaźniki, radiostop, airsound4-5 (2026-12-27)
- Dopasowane do zdarzeń (znaczenie wg własnych założeń, `ASSUMPTION`, bo brak dokumentacji MaSzyny w sieci i na dysku): `relay` raz przy zmianie nastawnika, `pneumaticrelay` raz przy ruchu rączki kranu, `radiostop` raz po naciśnięciu `radiostop_sw` w kabinie, `airsound4` (`air_apply`) pętla przy napełnianiu cylindrów, `airsound5` (`air_release`) pętla przy opróżnianiu.
- Kod: `e3d_import.cpp` (mapa nazw), `loco_sound.cpp/.hpp` (nowe rodzaje i zdarzenia), `app.cpp` (stan `notch`, `valveNotch`, `radioStop`). Lokalny `sounds.txt` SU46 ma nowe linie.
- Radiostop tylko gra dźwięk; nie hamuje pociągu (brak takiej funkcji w symulacji).
- Debug 101/101, build RelWithDebInfo OK. W grze nie słuchałem.

RAPORT DLA PLAN:
Dźwięki `relay`, `pneumaticrelay`, `radiostop`, `airsound4-5` podpięte do zmiany nastawnika, ruchu kranu, przycisku radiostopu i napełniania/opróżniania cylindrów. Znaczenia to założenia (ASSUMPTION). Radiostop nie uruchamia hamowania.

## S3.6 poprawki wg kodu MaSzyny (2026-12-27)
- Źródło: `MaSzyna-EU07/maszyna` (`vehicle/Train.cpp`, `DynObj.cpp`, `McZapkie/hamulce.cpp`, `Gauge.cpp`). Znaczenia: `airsound4`/`airsound5` to szumy kranu FV4a: fala po luzowaniu (komora X) i odpowietrzanie komory czasowej (T), a nie hamowanie; `airsound`/`2`/`3` jak dotąd; `localbrakesound`/`2` to syk hamulca pomocniczego (luzowanie/hamowanie); `relay` to przekaźniki trakcji (zmiana nastawnika, automatyka, start silnika), `pneumaticrelay` to zawory EP (SU46 ich nie ma, więc go nie gram); `radiostop` to pętla, gdy radio włączone i radiostop zadziałał.
- Kod: `loco_sound` (`air_wave`, `air_time`, `local_apply`, `local_release`, `relay`, `radiostop`; obwiednie to ASSUMPTION), `train.cpp` (`radio`, `radiostop`: zatrzask hamowania nagłego do zatrzymania), `DeviceDef` typy `radio`/`radiostop`.
- Radio: nowe rodzaje kontrolek `kCabSelector` (kanał 1..10) i `kCabKnob` (głośność 0..1, domyślnie 0,5), klik/kółko/prawy klik i panel F3; `radiocall3_sw` (ZEW) to przycisk bez funkcji (brak odbiorców).
- Hamulec pomocniczy: importer mnoży skalę przez 10 (MaSzyna: pozycja 0..10, kąt = skala x pozycja x 360), SU46 ma 180 stopni. Lokalny model SU46 zaimportowany ponownie, `sounds.txt` odnowiony (126 linii).
- Debug 101/101. Build gry i edytora OK; sam SU46 nie da się uruchomić z linii poleceń, więc kabiny w grze nie oglądałem.

RAPORT DLA PLAN:
Dźwięki i radio dopasowane do tego, co robi kod MaSzyny; hamulec pomocniczy SU46 obraca się o pełne 180 stopni. Radiostop działa jak w MaSzynie (hamowanie nagłe do zatrzymania). Kanał i głośność radia są ustawiane, ale nic jeszcze z nich nie korzysta. Nie sprawdzone w uruchomionej kabinie.

## S3.6 ZEW 3 (2026-12-27)
- `radiocall3_sw` (ZEW 3) gra dźwięk `24150_koliber_zew3` raz na naciśnięcie, gdy radio jest włączone i kanał to nie 10 (jak `OnCommand_radiocall3send` w MaSzynie). Plik nie jest w `.mmd`, importer dokłada go sam, gdy kabina ma `radiocall3_sw`; odbiorców wiadomości w symulacji nadal nie ma. Debug 101/101.

## S3.6 nazwy i urządzenia dla każdego pojazdu (2026-12-27)
- Panel F3 pokazywał surowe klucze (`fuse_bt`). Teraz `te::dyn::cabLabel` (`engine/dyn/src/cab_keys.cpp`) daje polskie nazwy ze wszystkich kluczy z `Train.cpp` MaSzyny (ok. 130 ręcznych, reszta wzorce i nazwa zastępcza).
- `autoDevices`: urządzenia z samych nazw kontrolek (dmuchawy, wyłączenie dmuchaw, ogrzewanie, antislip, profile hamulca, ograniczenie prądu, radio, radiostop, wysoki ton syreny), dodawane przy wiązaniu kabiny (`DemoSim::bindCabControls`), więc każdy zaimportowany pojazd je dostaje; `.veh` ma pierwszeństwo. Limit urządzeń 16.
- Bez funkcji w symulacji: `fuse_bt`, `waterheater_sw`, `universal*`, drzwi, pantografy, falowniki, tempomat, `radiocall1/3` poza dźwiękiem. Test "cab keys" i Debug 102/102.

RAPORT DLA PLAN:
Przyciski kabiny mają czytelne polskie nazwy, a funkcje podstawowych przełączników (dmuchawy, ogrzewanie, radio, radiostop, antislip, profile hamulca, wysoki ton syreny) włączają się same dla każdego pojazdu importowanego z MaSzyny. Pozostałe klucze (drzwi, pantografy, falowniki itd.) mają nazwę, ale jeszcze nie działają, bo symulacja nie ma tych układów.

## S1.3 zapasowe źródło OSM i okno PBF (2026-12-27)
- `generator_panel.cpp`: po Overpass kolejne źródło to API OSM `map.json` (kafelki z podziałem na ćwiartki przy kodzie 400, scalanie bez duplikatów, `appendElements`); gdy oba zawiodą, okno modalne "Brak danych OSM" (przycisk Geofabrik, wybór pliku `.osm.pbf`). Format odpowiedzi API sprawdzony na prawdziwym żądaniu (mały obszar, 233 KB); logikę scalania sprawdziłem osobnym skryptem na tej odpowiedzi. Nie uruchamiałem generatora w grze.
- API nie ma sąsiednich stacji (15 km), więc przy tym źródle tylko obszar stacji.
- Docs: `tools/osm_data/main_dF.md`.

RAPORT DLA PLAN:
Generator ma teraz trzy stopnie: Overpass, oficjalne API OSM (sam obszar), a przy braku obu okno z prośbą o plik PBF. Dowolne miejsce na świecie działa bez ręcznego pobierania, dopóki któryś serwer odpowiada. Nie sprawdzone w uruchomionym generatorze.

## S1.2 budynki z relacji multipolygon (2026-12-27)
- `station_generator.cpp::buildBuildings`: budynek zapisany jako relacja `type=multipolygon` z tagiem `building` (tagi na relacji) daje budynek z każdego pierścienia `outer`; wysokość, klasa i dach jak dla linii. Relacje z dziedzińcem większym niż 12% pola obrysu są pomijane (format `.stn` nie ma otworów), liczone w `skipped`. Dane lokalne: bedzin 5 takich relacji (4 z otworami), dabrowa 8 (6), zawiercie 7 (3), więc większość nadal odpada.
- Test "generator: a building mapped as a multipolygon relation ..." (przekształca 40 budynków z linii w relacje, liczba budynków bez zmian). Debug 103/103.
- Nie zrobione z S1.2: otwory w budynkach (format `.stn` i renderer), `building:colour` / `roof:colour` (wymaga koloru wierzchołków albo materiałów, decyzja właściciela), elementy dachów `c_roof_*`, nowe materiały terenu (paint ma 4 sloty: piasek, trawa, żwir, asfalt; więcej wymaga rozszerzenia `kPaintMaterials`, palety edytora i formatu), `barrier=hedge`, semafory `ps2_rail`, zrzuty przed/po.

RAPORT DLA PLAN:
S1.2 posunięte o budynki z relacji multipolygon (bez dziedzińców). Reszta punktu 1 (kolory budynków, dachy, więcej materiałów terenu, żywopłoty, semafory, otwory w budynkach) czeka; część wymaga decyzji właściciela (kolor wierzchołków, rozszerzenie formatu).

## S1.2 więcej materiałów terenu (2026-12-27)
- Malowanie podłoża ma 7 materiałów (było 4): dodane 5 pole orne, 6 beton, 7 goła ziemia (`kPaintMaterials`, tekstury proceduralne w `scenery_visuals.cpp`, paleta i kolor kursora w `track_editor.cpp`; sloty meshy 6..12 wolne). Format `.stn` bez zmian (starsze pliki ładują się jak dotąd), opis w `formats/stn.md`.
- Generator (`paintLines`): najpierw szeroki teren (`farmland` 5, `industrial`/`retail`/`commercial` 6, `farmyard` 7), potem szczegóły (parking 4, piasek/plaża/plac zabaw 1, budowa/nieużytki/kamieniołom/skała 3, targ i `place=square` 6). Pozostałe `landuse` (trawa, łąka, park, cmentarz) zostają trawą.
- Test: Będzin daje `gp 6`, 7 materiałów ładuje się. Debug 104/104, build gry i edytora OK. Wyglądu w grze nie oglądałem ani nie robiłem zrzutów.
- Nie zrobione z S1.2: otwory w budynkach, `building:colour`/`roof:colour`, elementy dachów, `barrier=hedge`, semafory, zrzuty przed/po.

RAPORT DLA PLAN:
Teren ma więcej materiałów (pole, beton, ziemia), a generator maluje nimi tereny przemysłowe, handlowe, pola i place. Kolory tekstur dobrane na oko (proceduralne), do oceny wzrokiem. Reszta S1.2 jak w poprzednim wpisie.

## S1.2 kolor ścian z building:colour (2026-12-27)
- Decyzja DEV (bez koloru wierzchołków): 10 odcieni (`te/core/building_tints.hpp`), generator zamienia `building:colour` (nazwa albo `#rgb`/`#rrggbb`) na najbliższy odcień i dopisuje `@rrggbb` do klasy (`bld.<klasa>@<hex>`, bez zmiany parsera `.stn`). Gra tworzy materiał elewacji na klasę i odcień (mnożnik koloru tekstury, `scenery_visuals.cpp`); chunk kind klas przeniesiony z 20 na 100 (klasy x 11 materiałów).
- Test "building:colour picks a wall tint ..." (dane Będzina z dopisanymi kolorami), Debug 105/105. Opis w `formats/stn.md`. Dąbrowa Górnicza ma 1254 budynki z kolorem.
- Nie zrobione z S1.2: `roof:colour`, otwory w budynkach, elementy dachów, `barrier=hedge`, zrzuty przed/po. Semaforów nie robię (decyzja właściciela).

RAPORT DLA PLAN:
Budynki z `building:colour` dostają odcień ścian (10 odcieni), niezależnie od klasy elewacji. `roof:colour` czeka. Wygląd do oceny wzrokiem.

## Domy na ulicach, paczki Kenney CC0 (2026-12-27)
- **Budynki na jezdni:** `buildingOk` odrzuca budynek, którego ściana (próbkowana co 1,5 m) wchodzi w pas drogi lub jest bliżej niż 0,4 m od jej krawędzi (`kBuildingRoadClear`, `m_roadIndex`). Dąbrowa Górnicza: 3120 → 2749 budynków (371 odpadło). Test "building walls stay off the road surface" sprawdza Będzin (żaden wierzchołek budynku w jezdni).
- **Assety CC0 (pobrane za zgodą właściciela z prośby "pobierz jakie trzeba", pliki poniżej 10 MB):** Kenney City Kit Industrial 2.0 (5,0 MB) i Retro Urban Kit 2.0 (2,2 MB) z OpenGameArt, licencja CC0 (License.txt w paczkach). Rozpakowane do osobnych folderów poza repo, nic nie uruchamiane. Konwersja `Tools/kenney_pack.py` (osadza teksturę, skala, DDS 128 px przez texcook): `pack/kenney_industrial/prop` (kontenery a/b/c, zbiorniki), `pack/kenney_retro_urban/prop` (palety, śmietnik). Wpis w `SOURCES.md` (tylko moje dwa wiersze, resztę zmian MODEL zostawiłem).
- Generator: rekwizyty na `landuse=industrial` losują też kontenery Kenneya, zbiorniki, palety i śmietnik (`kYard`, 13 modeli).
- Nie zaimportowane: PS1/PSX Industrial Pack #1 i Elegant Crow (itch.io, wymagają kliknięcia w stronie, nie dają się pobrać poleceniem); budynki Kenneya (hale a-t) czekają na stawianie wg obrysu.

## S1.2 kolor i rodzaj dachu, elementy dachów (2026-12-27)
- `roof:material` / `roof:colour` -> rodzaj tekstury dachu (`^kind` w klasie budynku, `roofSuffix` w generatorze, parsowanie w `scenery_visuals.cpp`), bez nowych materiałów (osiem istniejących rodzajów).
- Rekwizyty na dachach: pole `elevation` w `Prop` / `.stn` (`prop ... wys. śr. podniesienie`), generator (`buildRoofProps`) stawia komin na dachach dwuspadowych oraz wentylator, klimatyzator i antenę na płaskich (do 700 na stację, deterministycznie z seedu). Zrzut Dąbrowy: kominy stoją na kalenicy.
- Testy: rozszerzony test koloru ścian (dachy i podniesione rekwizyty), 10 filtrowanych testów OK.
- Nie zrobione z S1.2: otwory w budynkach, `barrier=hedge`, lukarny i świetliki, budynki Kenneya wg obrysu.

## S1.2 dziedzińce w budynkach (2026-12-27)
- Relacje multipolygon z otworami: `bridgeHoles` w `station_generator.cpp` łączy otwór z obrysem mostkiem zerowej szerokości (jeden pierścień z podwojonymi punktami), bez zmian formatu i renderera. Zamiast pomijania relacji z dużym dziedzińcem budynek jest budowany. Zrzut: dach z dziurą nad dziedzińcem OK.
- W danych Dąbrowy tylko 1 budynek z dziedzińcem leży w obszarze stacji. Test "courtyard buildings become one ring ..." (Dąbrowa) i 2 pozostałe testy relacji OK.
- Nie zrobione z S1.2: `barrier=hedge`, lukarny i świetliki, budynki Kenneya wg obrysu, zrzuty przed/po. Semaforów nie robię.

RAPORT DLA PLAN:
S1.2 prawie zamknięte: kolory ścian i dachów, rodzaje dachów, elementy na dachach, materiały terenu, relacje multipolygon z dziedzińcami, odstęp budynków od dróg. Zostały żywopłoty, lukarny i budynki Kenneya wg obrysu (opcjonalnie) oraz semafory, których właściciel nie chce.

## S1.2 żywopłoty, lukarny, świetliki (2026-12-27)
- Żywopłoty: rodzaj płotu 4 (`kFenceKinds = 5`), `barrier=hedge` w generatorze, zapytaniu Overpass i filtrze PBF; model `hedge` z `Tools/make_hedge.py` (2 m, fazowany prostopadłościan z teksturą liści), linia w `fences.txt`, pozycja "hedge" w edytorze. Obecne pliki OSM w repo nie mają żywopłotów (starsze zapytanie), więc trzeba je pobrać ponownie, żeby się pojawiły. Na zrzucie z podmienionymi płotami żywopłot się ładuje.
- Lukarny (`c_roof_dormer`) na połaciach dachów dwuspadowych i świetliki (`c_roof_skylight`) na płaskich; limit rekwizytów dachowych 1200 na stację.
- Nie zrobione: hale Kenneya wg obrysu (wymagają dopasowania modelu do dowolnego obrysu; zostają jako rekwizyty w planie), zrzuty przed/po jako osobne zestawy (są zrzuty z devloga i z tej sesji).
- Poprawki po zgłoszeniu: szczyt dachu próbkował szarą płytkę atlasu, teraz gładki fragment ściany (kolor i odcień ściany); loader glTF (`gltf.cpp`) szuka tekstury po nazwie obrazu, gdy `.glb` ma obraz wbudowany bez `uri` (modele `c_roof_*` i inne z `ps2_buildings` były bez tekstur). Test `fence 4` w `world_tests.cpp` zmieniony na `fence 5`. Testy wąskie 24/24, pełne 106/106 przed tymi trzema poprawkami.

RAPORT DLA PLAN:
S1.2: żywopłoty, lukarny i świetliki gotowe; naprawione szczyty dachów i brakujące tekstury kominów, lukarn i innych modeli `ps2_buildings`. Zostają hale Kenneya wg obrysu (opcjonalnie), ponowne pobranie danych OSM (żywopłoty) i test PBF na prawdziwym pliku.

## Teren z NMT GUGiK (2026-12-28)
Na prośbę właściciela ("pobierz dane nie tylko z OSM, ucięte, z wysokością"): `te/osm/nmt.*` (rzut PL-1992 sprawdzony na Śnieżce: 1602 m z usługi, plik testowy `tests/data/nmt_60.tif` to prawdziwa odpowiedź GUGiK), parser GeoTIFF, siatka 8 m (`te::world::Terrain`, `hm`/`hr` w `.stn`), pobranie w `GeneratorPanel::generate` z cache obok danych OSM, spłaszczanie terenu przy torach, ziemia jako jedna siatka (`addTerrainGround`), drogi/budynki/drzewa/rekwizyty na wysokości terenu. Będzin: 454 x 333 węzłów, -39 do +11 m, pobranie 2,3 MB. Testy: 2 nowe (projekcja, TIFF, siatka, zapis `.stn`), filtr 21+ przeszedł. BDOT10k: usługa WFS daje tylko spis paczek powiatów (nie obiekty po obszarze), wymaga zgody na pobranie ZIP-a. Do poprawy (w `work.md` pkt 0c): cienkie linie na dalekim polu, tory płaskie, światy `.wld`.

RAPORT DLA PLAN:
Teren z wysokościami (NMT GUGiK, tylko obszar stacji, ok. 2 MB) działa od pobrania po render w grze; tory zostają płaskie, teren przy nich spłaszczony. Zostały: ciągła siatka poza obszarem (szpary), profil pionowy torów z NMT, światy wielostacyjne, panel (pasek pobierania) i BDOT10k (potrzebna zgoda na pobranie paczki powiatu).

## Tory z wysokościami, nastawnie, pełne stacje, pasek ładowania (2026-12-28)
- **Tory z NMT:** generator (`trackProfile`) liczy wysokości torów z terenu (węzły sieci, wygładzenie po sieci, limit 25 ‰ na segment), zapisuje `s` z wysokościami, teren przy torach schodzi z poziomu toru (6 m) do pełnego terenu (60 m). Perony, przejazdy i słupki płotów na wysokości terenu. Wysokości torów: Będzin -35..-25 m (max 18 ‰), Dąbrowa -1..9 m, Łazy ŁC -18..4 m.
- **Pełne stacje:** wielokąty `bedzin`, `dabrowa_gornicza` i `lazy_lc` (dawniej `zawiercie`, nazwa "Łazy ŁC") rozszerzone o otoczkę wypukłą punktów stacji (przystanki Będzin Miasto i Ksawera, nastawnie, stacja Dąbrowa Górnicza, Łazy ŁC); Będzin Miasto leżał poza dawnym wielokątem. Dla Łazów dociągnięto z API OSM tylko brakujący prostokąt (2,8 MB). Wszystkie stare stacje usunięte i wygenerowane od nowa (`zaglebie.wld` wskazuje `lazy_lc`). Pobrane łącznie w tej sesji ok. 19 MB (limit właściciela 100 MB).
- **Nastawnie:** rekord `sb` (nazwa nad dachem), domek z obrysu OSM, napis w grze, pole "Signal box labels" w menu deweloperskim (domyślnie włączone).
- **Teren:** ziemia poza siatką jako regularna siatka 64 m opadająca z odległością (koniec "sufitu" widocznego z doliny), siatka pomocnicza renderera pod najniższym punktem terenu (to ona robiła "kratę" w niebie).
- **Pasek ładowania generatora:** nowy wygląd (`ui::busyOverlay`: karta, żółty pasek z postępem i procentami, etap z 4, czas), pobranie NMT z postępem, generowanie w tle.

RAPORT DLA PLAN:
Tory mają profil pionowy z NMT, teren przy nich wynika z toru, perony i drogi idą za terenem; trzy stacje (Będzin, Dąbrowa Górnicza, Łazy ŁC) wygenerowane od nowa z pełnymi obszarami i nastawniami z napisami. Do zrobienia: poziomy odniesienia stacji w świecie `.wld`, normy spadków, test pobierania przez panel i pasek w grze.

## Poprawki po testach właściciela (2026-12-28, wieczór)
Budynki stoją równo (jeden poziom podstawy z średniej narożników, ściany sięgają do najniższego narożnika; dachowe rekwizyty liczone od tej podstawy), przejazdy kolejowe bez opadających do y = 0 najazdów, wykop/nasyp przy torach łagodniejszy (nachylenie najwyżej 1:2, wygładzenie, strefa płaska 8 m), tory wierniej za NMT (mniej wygładzania, spadek do 30 ‰), siatka terenu 6 m zamiast 8 m. Usunięte losowe kontenery, zbiorniki, palety i śmietniki na terenach przemysłowych; na nastawniach nie ma rekwizytów dachowych. Ekran ładowania przy wczytywaniu stacji, świata i mapy (też w edytorze), w edytorze nie pojawia się już pociąg gracza.

## 2026-12-28 Ekrany ładowania, wybór stacji, chodniki, pola
- Ekran ładowania przy starcie i przy wczytaniu stacji/mapy; ładowanie z edytora odroczone poza klatkę UI (poprawka crasha po kliknięciu stacji); test `--switch-station` OK (bedzin -> lazy_lc bez crasha).
- Menu "Wybierz stację…" (karty) w edytorze.
- Chodniki (1,5 m) przy ulicach >= 5 m, budynki i drzewa odsunięte; pola (farmland) malowane w całości (przycięte do pierścienia stacji), tekstura zboża w rzędach; stacje wygenerowane od nowa.
- Nie uruchomiono ponownie testów te_tests po tych zmianach (tylko build i zrzuty).
RAPORT DLA PLAN: ładowanie/wybór stacji/chodniki/pola gotowe; testy do przebiegu.
