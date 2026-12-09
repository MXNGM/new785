# M4: Normalny tor (1435 mm) ✅ (resztki w `M+.md`)

**Cel:** grywalna podstawa na 1435 mm. SM42 symulowana według prawdziwych danych, ciągnie
węglarki po torze z profilem i przechyłką, a edytorem da się zrobić stację „na serio”.
Wąski tor jest wyłączony z gry, ale kod nie traci ogólności rozstawu.

Kroki robimy w tej kolejności. Każdy kończy się buildem bez ostrzeżeń i testem.

## 1. Wyłączenie 785 mm z gry ✅
**Tylko 1435 i wyłącznie 1435, dopóki właściciel nie odblokuje reszty.** Rozstaw jest flagą
stacji (`gauge`), bo docelowo gracz zrobi stację w dowolnym rozstawie (nawet 670 mm).
- Lista obsługiwanych rozstawów w jednym miejscu, na razie `{1435}`. Stacji ani pojazdów
  o innym rozstawie nie da się wczytać: nie ma ich w panelu ani w `--station` / `--loco`,
  a próba daje czytelny komunikat.
- Pliki 785 (stacje, `.veh` Lxd2 i WLs150) zostają w `assets/`. Kod 785 zostaje, nie usuwamy go.
- Testy specyficzne dla 785 (WLs150, Lxd2) wyłączamy. Testy rozstawu jako parametru zostają,
  np. tor i pojazd 1000 mm w teście.
- Zasada rozstawu: na tor o danym rozstawie wjeżdża tylko tabor tego rozstawu (lokomotywy, wagony,
  cały tabor); sprzęgać się da tylko tabor tego samego rozstawu.
- Nic nie może zakładać 1435 na sztywno. Rozjazdy, międzytorza i skrajnia zależą od rozstawu
  przez tabele. Docelowo dowolny rozstaw (600, 750, 785, 1000, 1435, 1520, 1668).

**Gotowe, gdy:** gra startuje i pokazuje tylko 1435, a test z innym rozstawem przechodzi.

Zrobione: `engine/rail/include/te/rail/supported_gauges.hpp` (`kSupportedGauges`, `isSupportedGauge`,
`firstUnsupportedGauge`). Bramki: skan stacji, `loadMap`, `buildStation`, pojazdy w `DemoSim`, edytor
(tylko 1435), komenda kładzenia toru. Testy 785 w `tests/` zostają zielone (to testy silnika).

## 2. Dane techniczne SM42 i węglarki Eaos (z internetu) ✅
Właściciel nie ma dokumentacji, więc Claude szuka danych sam (WebSearch/WebFetch).
Wyniki trafiają do `docs/vehicles/sm42.md` i `docs/vehicles/eaos.md`, z linkiem przy każdej
wartości. Wartości niepotwierdzone oznaczamy w kodzie `ASSUMPTION`.

- **SM42 (Fablok 6D):**
  - silnik a8C22: moc, obroty biegu jałowego i maksymalne, moment, zużycie paliwa, temperatury
    pracy wody i oleju;
  - prądnica główna i jej wzbudzenie, 4 silniki trakcyjne (prądy, charakterystyki), pozycje
    nastawnika, ewentualne osłabianie pola;
  - chłodzenie: wentylator, żaluzje, termostaty;
  - pneumatyka: sprężarka, zbiornik główny, FV4a, hamulec dodatkowy, ręczny;
  - obwody pomocnicze: bateria, pompa paliwa, pompa oleju, procedura rozruchu;
  - zabezpieczenia: czuwak / SHP;
  - układ kabiny i pulpitu (przyda się w M7).
- **Węglarka Eaos:** masa własna, ładowność, długość, wózki, hamulec (zawór, nastawy G/P,
  próżny/ładowny).

**Gotowe, gdy:** oba pliki mają źródła, a wartości są w `.veh`.

Stan: `docs/vehicles/sm42.md` (z DSU JSW Logistics 2019, skill `/tabor`) i `eaos.md` są, z linkami. Eaos 430Wa i SM42 wpisane do `.veh`.
SM42: gabaryty, masa, moc 588 kW, siła 228 kN, 90 km/h potwierdzone. **Brakuje** danych do kroku 3
(obroty, prądnica, silniki trakcyjne, nastawnik, chłodzenie, sprężarka, rozruch). Publiczne strony
ich nie mają: potrzebna instrukcja obsługi SM42 (DTR) albo forum; jeśli masz, wrzuć do `docs/vehicles/`.

### Pojazdy jako mody ✅
Gra bez modów jest pusta. Treść leży w `assets/mods/` w folderach według rodzaju (decyzja właściciela,
bez manifestów): `mods/vehicles/` (lokomotywy i wagony `.veh`), `mods/stations/` (`.stn`), `mods/tracks/`
(prefaby rozjazdów), `mods/consists/default.txt` (skład gracza do czasu launchera M4.5). Gra szuka plików
także w podfolderach do 5 poziomów (`mods/vehicles/sm42/sm42.veh`). Opis: `te/world/mods.hpp`.
Nic w kodzie nie zna SM42 ani rozjazdu po nazwie (wbudowane definicje zostają tylko jako zapas dla testów).
Modele 3D i skrypty dojdą później (`BACKLOG.md`).

## 3. Framework podzespołów i SM42 „naprawdę” ✅ (bez ogólnych domen)
- Framework podzespołów (przeniesiony z dawnego planu WLs150): domeny (mechanika, elektryka,
  pneumatyka, chłodzenie), wielotaktowość (podzespół może tykać rzadziej), połączenia jako
  indeksy, zero alokacji w ticku, zmiany stanu tylko przez komendy.
- SM42 na frameworku:
  - uruchamianie po kolei: bateria, pompa paliwa, rozruch, obroty;
  - silnik spalinowy (moment, obroty, temperatury);
  - przekładnia elektryczna: prądnica i silniki trakcyjne;
  - chłodzenie i sprężarka;
  - usterki od złej jazdy: przegrzanie, przeciążenie prądowe.
- Przełączniki na razie w panelu debug i pod bindami. Kabina 3D dopiero w M7.

Zrobione (dane zgadywane, `ASSUMPTION`, do poprawy po research): `engine/dyn/.../diesel_electric.hpp`:
bateria, pompa paliwa i oleju, rozruch (ciśnienia, ładowanie akumulatora), regulator obrotów z opóźnieniem,
paliwo, chłodzenie (żaluzje, wentylator, termostat, wyłączenie od przegrzania), nagrzewanie silników
trakcyjnych (wyłączenie od przeciążenia), sprężarka zależna od obrotów. Część termiczna tyka 10 Hz.
Stan i parametry w `VehicleDef::diesel` / `TrainVehicle::diesel` (POD, bez alokacji), parametry w `.veh`
(`diesel.*`), komendy `LocoSwitchCommand` i `AutostartCommand`, panel w grze, `--autostart`.
Dane SM42 z DSU: masa 74 t, nastawnik 0–11 (pozycje 1–4 na obrotach jałowych 496, potem 570–1000 obr/min),
obroty 496–1000, rozruch 127 obr/min, olej 0,3 MPa jałowy i 0,5 MPa znamionowy, 224 g/kWh (155 l/h), zbiornik 800 l,
sprężarka 3400 l/min (napęd od silnika, proporcjonalnie do obrotów), regulator 0,7/0,8 MPa, prąd ciągły silników
272,5/556 A, siła rozruchowa 245 kN. Czuwak (przełącznik + przycisk Spacja, 60 s, ostrzeżenie 6 s przed
hamowaniem nagłym), wyłączony domyślnie.
**Nie zrobione:** ogólny framework domen i osobny model prądnicy (napięcie, prąd), osłabianie pola, trakcja
wielokrotna, SHP, charakterystyka F(v) poza modelem moc/siła.

**Gotowe, gdy:** SM42 uruchamia się po kolei jak prawdziwa, przy złej jazdzie się przegrzewa
albo wyłącza, a test potwierdza osiągi z danych (siła rozruchowa, prędkość maksymalna).

## 4. Profil pionowy i przechyłka ✅
- Pochylenia (‰) i łuki pionowe w torze, przechyłka (mm) na łukach z rampami. Nowa wersja
  formatu toru, stare wersje nadal czytane.
- Fizyka bierze pochylenie z profilu (siła z pochylenia już jest). Przechyłka idzie do
  rysowania, a później też do sił w łuku (niedobór przechyłki).
- Edytor: ustawianie pochylenia i przechyłki na odcinku.

**Gotowe, gdy:** na torze z górką i łukiem z przechyłką skład zwalnia pod górę zgodnie z oporem,
a łuk jest rysowany pochylony.

Zrobione: format toru v3 (przechyłka na segment, rampa liniowa, v1 i v2 nadal czytane), `track_profile.hpp`
(`cantAt`, `rollAt`, `gradePermille`, `maxCurveSpeed`, `recommendedCant`), rysowanie (szyny, podsypka i
podkłady przechylone, wewnętrzna szyna zostaje na wysokości), `SetProfileCommand`, narzędzie edytora
„4 Grade / cant” (pochylenie w ‰ z przesunięciem następnych torów, przechyłka na początku i końcu), tor
demo ma przechyłkę na łukach. Pochylenie w fizyce brały już z geometrii (siła z pochylenia).
**Nie zrobione:** siły w łuku z niedoborem przechyłki (jest tylko `maxCurveSpeed` do podglądu),
pochylenie pojazdów na rysunku, przechyłka w plikach `.stn`, łuki pionowe jako osobny obiekt.

## 5. Perony w mapie ✅
- Perony z OSM i z edytora zapisują się w `.785t` (dziś mapa ich nie trzyma).
- Perony to jednokolorowe klocki: wysokość (0,55 / 0,76 / 0,96 m), długość, szerokość,
  krawędź co najmniej 1,75 m od osi toru.
- Edytor: stawianie, przesuwanie i usuwanie peronu.

**Gotowe, gdy:** peron postawiony lub zaimportowany przeżywa zapis i wczytanie mapy.

Zrobione: `te/world/platform.hpp` (peron z wysokością, odstęp krawędzi ≥ 1,75 m od osi toru, wybieranie),
sekcja `PLAT` w `.785t`, opcjonalna wysokość w rekordzie `p` pliku `.stn`, perony w `DemoSim`
(`AddPlatformCommand`, `MovePlatformCommand`, `DeletePlatformCommand`, walidacja odstępu), narzędzie
edytora „5 Platform” (stawianie, przesuwanie, usuwanie, wysokość 0,55 / 0,76 / 0,96 m). Perony nie są
objęte undo.

## 6. Edytor „profesjonalny” ✅ (resztki w `M+.md`)
Do robienia stacji na serio (przeniesione z dawnego BACKLOG):
- Rozjazdy jako obiekty z katalogu: Rz 190-1:9, 300-1:9, 500-1:12, angielskie, krzyżownice
  i skrzyżowania torów (model toru dostaje węzeł typu „crossing”).
- Tory równoległe: połączenie dwóch torów jednym kliknięciem (rozjazd, prosta 1:n, rozjazd),
  drabinka rozjazdów, tor równoległy w zadanym międzytorzu (4,75 / 4,5 m).
- Przesuwanie i edycja węzłów uchwytami, zmiana promienia i długości odcinka, krzywe
  przejściowe (klotoida).
- Zaznaczanie wielu elementów, kopiuj i wklej, przesuwanie i obrót całych fragmentów.
- Wymiarowanie na ekranie (długości, R, kąty, odległości między torami), widok z góry 2D.
- Podkład: schemat albo ortofotomapa jako tekstura na ziemi do odrysowania.
- Nazwy i numery torów i zwrotnic, kozły oporowe, ukresy, długości użyteczne.
- Obrotnica: tor obrotowy jako obiekt z gwiazdą torów wyjściowych. Import OSM dziś przerywa
  tor w tym miejscu, ma tu zakładać obrotnicę.

Zrobione: zaznaczanie wielu segmentów (do 64), kopiuj i przesuń z obrotem (narzędzie „7 Select / copy”,
`PasteTrackCommand`: kopiuje też złącza i rozjazdy między zaznaczonymi), katalog rozjazdów (Rz 190-1:9, 300-1:9, 500-1:12; wybór w narzędziu „2 Switch”),
tory równoległe w zadanym międzytorzu (narzędzie „6 Parallel”, 4,75 / 4,50 m lub dowolne, `ParallelTrackCommand`).
Dalej zrobione (2026-12-09):
- Rozjazdy jako prefaby z modów (`mods/tracks/*.txt`: PKP Rz 190-1:9, 300-1:9, 500-1:12, 760-1:14, 1200-1:18,5)
  oraz „custom”: wpisujesz R i 1:n, „save to my list” dopisuje go do `mods/tracks/user.txt`. Geometria
  rozjazdu (R, kąt) jedzie w komendzie, nie numer z listy.
- Narzędzie „2 Switch” ma trzy tryby: rozjazd, **połączenie torów** (rozjazd, prosta 1:n, rozjazd do toru
  równoległego, `CrossoverCommand`) i **drabinka** (N nowych torów równoległych w zadanym międzytorzu
  i długości, `LadderCommand`). Geometria w `te/rail/station_layout.hpp` (`planCrossover`, `planLadder`).
- Narzędzie „8 Numbers / buffer stops”: numer toru (cały tor między rozjazdami, `trackRun`), numer zwrotnicy,
  kozioł oporowy na wolnym końcu. Format toru v4 (numer toru i kozły w segmencie), w `.stn` rekordy `t` i `b`.
- Narzędzie „9 Handles”: przeciąganie węzła albo końca toru (styczne zostają, `MoveEndCommand`), zmiana
  długości i promienia odcinka z wolnym końcem (`ReshapeSegmentCommand`).
- Ukresy (3,5 m między osiami dla 1435) liczone dla każdej zwrotnicy i rysowane; długość całkowita
  i użyteczna toru (między ukresami) przy numerze toru.
- Wymiarowanie (checkbox „Dimensions”): długość i R każdego odcinka, międzytorze pod kursorem.
- Widok 2D z góry (F2 albo checkbox): kamera ortograficzna, WASD przesuwa, kółko przybliża, Q/E obraca.
- Złożone edycje (połączenie, drabinka, uchwyt) są cofane same, jeśli psują walidację toru.
- Testy: `tests/editor_tests.cpp` (komendy edytora na `DemoSim`), `rail_tests.cpp`, `world_tests.cpp`.
**Odłożone do `M+.md`:** skrzyżowania i rozjazdy krzyżowe (węzeł „crossing”), klotoida, podkład, obrotnica.

**Gotowe, gdy:** da się w edytorze odtworzyć stację wielkości Będzina: rozjazdy z katalogu,
tory równoległe, numery, perony i kozły.

## Gotowe, gdy (cały etap)
SM42 z kilkoma węglarkami Eaos uruchomiona po kolei jedzie po stacji z profilem i przechyłką,
zbudowanej w edytorze lub zaimportowanej z OSM, a gra nie pokazuje nic z 785 mm.

## Uwagi
- Łazy usunięte z planów.
- Multiplayer i dźwięk poza M4, ale nie projektuj niczego, co by multiplayer wykluczało.
