# Symulacja: tory, dynamika pociągów, podzespoły, świat

## 1. Tory (`engine/rail/`)

- **Graf torów**: węzły (`TrackNode`) i odcinki (`TrackSegment`). Każdy odcinek to
  **splajn** z parametryzacją po długości łuku (arc length): pozycja na torze to
  `(segmentId, s)`, gdzie `s` to metry od początku odcinka (double).
  - Geometria: proste, łuki i krzywe przejściowe (klotoidy). Na start dopuszczalne są
    kubiczne Hermite/Bezier z tablicą LUT s → t. API ukrywa reprezentację, żeby
    potem dało się podmienić na klotoidy bez zmian w fizyce.
  - Profil pionowy (pochylenie w ‰) i **przechyłka** jako osobne funkcje od `s`.
  - Odcinek zna swój **rozstaw** (785 mm, 1435 mm…), bo pojazdy go sprawdzają.
- **Zwrotnice**: węzeł z jednym wejściem i 2+ wyjściami oraz stanem przełożenia.
  Zmiana stanu tylko przez komendę. Później zależności (rygle, sygnalizacja).
- Przejście przez węzeł: funkcja `advance(pos, ds) → pos'` przechodzi przez kolejne
  odcinki zgodnie ze stanem zwrotnic. To jedyne miejsce, które zna topologię.
- Zapytania przestrzenne (gdzie jest najbliższy tor, raycast w tor) przez prosty
  grid / BVH per kafel.

## 2. Dynamika pociągu (`engine/rail/dynamics`)

Pociąg porusza się **wzdłuż toru** (1D), nie jako swobodna bryła 3D.

- **Pojazd** ma 2 wózki **albo sztywną ramę z osiami** (np. WLs150: układ C,
  3 osie w ramie, baza 2 m). Oba warianty muszą działać od początku. Każdy wózek
  lub oś skrajna ma pozycję `(segment, s)`. Pozycja i orientacja pudła w 3D wynika z pozycji wózków
  (wektor przód–tył) plus przechyłka.
- Stan dynamiki per pojazd: `s` (wzdłuż toru), `v`, masa, masa zredukowana
  (bezwładność wirujących mas), siły.
- **Siły**: trakcja (z modelu lokomotywy), hamowanie (z modelu pneumatyki),
  opory ruchu (wzór Davisa / polskie wzory na opory jednostkowe), opór od pochylenia
  `m·g·i`, opór łuku, przyczepność (ograniczenie siły stycznej `μ·N` z poślizgiem
  i boksowaniem).
- **Sprzęgi i zderzaki**: między sąsiednimi pojazdami składu element
  sprężysto-tłumiący z luzem (sprzęg ciągnie, zderzaki pchają, w środku luz).
  To daje realistyczne szarpnięcia przy ruszaniu i hamowaniu.
  - Sztywne sprężyny wymagają uwagi: **semi-implicit Euler z podkrokami** (np. 4–8
    podkroków na tick tylko dla łańcucha sprzęgów) albo rozwiązywanie ograniczeń
    (PBD). Wybór po teście stabilności (ROADMAP M3).
- **Kolizje między składami**: dwa pojazdy na tym samym torze (graf + przedziały `s`)
  stykające się zderzakami tworzą tymczasowy kontakt (te same zderzaki co w składzie).
  Pchanie cudzego pociągu i dobijanie do wagonów wynikają z tego samego modelu.
  Przy zbyt dużej prędkości zdarzenie „uderzenie” (uszkodzenia, później).
- **Wykolejenie** (później): kryterium Nadala na łukach/zwrotnicach, rozjechanie
  zwrotnicy, prędkość ponad limit. Wykolejony pojazd może przejść do Jolt jako bryła.
- **Wiele pociągów**: każdy skład to niezależna wyspa, więc można je liczyć równolegle.

## 3. Podzespoły lokomotyw (`engine/sim/`)

Cel: realizm „na poziomie komponentów”. Modelujemy elementy, które mają wpływ na
jazdę i mogą się zepsuć, ale bez przesady (nie liczymy rezystancji każdego przewodu).

- **Pojazd = zestaw podsystemów**, zdefiniowany danymi (plik definicji pojazdu),
  nie zakodowany na sztywno. Przykładowe domeny:
  - *elektryka*: pantograf, wyłącznik szybki, styczniki, **opory rozruchowe**
    (z modelem cieplnym, więc mogą się przepalić), silniki trakcyjne
    (charakterystyka, temperatura uzwojeń, **zużycie szczotek**), przetwornica,
    obwody sterowania,
  - *pneumatyka*: sprężarka, zbiornik główny, przewód główny, zawór maszynisty,
    zawór rozrządczy, cylindry hamulcowe, nieszczelności,
  - *spalinowe*: silnik (moment, obroty, temperatura, **filtr powietrza** z zapchaniem
    wpływającym na moc i dymienie), przekładnia,
  - *mechanika*: **zawieszenie / resory** (sprężyna + tłumik pionowo i poprzecznie
    na wózek, pobudzane nierównościami toru; wpływa na komfort, kamerę w kabinie,
    zużycie), zestawy kołowe (zużycie, płaskie miejsca po poślizgu).
- **Modele fizyczne skupione** (lumped): każdy element ma kilka zmiennych stanu
  (temperatura, ciśnienie, prąd, stopień zużycia) i proste równania (bilans ciepła,
  przepływ przez dyszę, prawo Ohma z rezystancjami elementów, a nie przewodów).
- **Wielotaktowość**: domena deklaruje częstotliwość (dzielnik ticku 60 Hz):
  - mechanika, trakcja i pneumatyka: co tick (60 Hz),
  - elektryka: co tick, z podkrokami, jeśli wymaga,
  - termika: 10 Hz,
  - zużycie i starzenie: 1 Hz.
- **Usterki**: system usterek oparty na stanie (np. temperatura oporu >
  próg → przepalenie z prawdopodobieństwem zależnym od przekroczenia; zużycie szczotek
  → iskrzenie, spadek mocy, w końcu przerwa). Usterki są zdarzeniami w symulacji,
  więc da się je replikować w multiplayerze.
- **Wydajność**: elementy tego samego typu z wszystkich pojazdów w jednej tablicy,
  aktualizowane hurtowo. Połączenia między elementami (kto zasila kogo) to indeksy
  ustalane przy ładowaniu pojazdu, nie wyszukiwanie w trakcie ticku.
- **Pierwsza lokomotywa: WLs150 (Lyd2), rozstaw 785 mm**, spalinowa z przekładnią
  mechaniczną. Karta danych (co wiemy, co wyliczone, czego brak):
  `mds/Docs/Documentation/vehicles/wls150.md`. Czytaj ją przed pracą nad tym pojazdem.
  **Nie zgaduj parametrów technicznych.** Jeśli brak danych, oznacz wartość jako
  `// TODO: placeholder` i zapytaj. Nowe dane dopisuj do karty.
- **Sterowanie**: kabina ma fizyczne elementy (nastawnik, bocznik, kranik,
  przełączniki). Gracz je przestawia (komendy), a one wpływają na obwody, nie
  bezpośrednio na „siłę pociągową”.

## 4. Świat z kafli-stacji (`engine/world/`)

- **Kafel (sceneria)** = stacja wraz z okolicą: własny układ współrzędnych (lokalny
  początek w środku kafla), teren, tory, sceneria, do **10×10 km**.
- **Połowa szlaku**: każda stacja zawiera swoją połowę szlaku do sąsiada. Złącze
  leży w „punkcie styku” w połowie szlaku.
- **Złącza (portale)**: kafel deklaruje wyjścia linii, np. „linia w kierunku A,
  2 tory, rozstaw 785, pozycja i kierunek w punkcie styku”. Złącza mają typ
  (liczba torów, rozstaw, elektryfikacja, typ blokady liniowej), więc
  kompatybilność da się sprawdzić. W punkcie styku tor jest prosty i poziomy
  na zadanej długości, co ułatwia łączenie dowolnych stacji.
- **Układ świata** (scenariusz / konfiguracja serwera) to lista kafli i połączeń
  „złącze X kafla A ↔ złącze Y kafla B”. Przy ładowaniu kafel B jest
  transformowany (obrót + przesunięcie), żeby jego złącze pasowało do złącza A,
  a grafy torów są sklejane w węzłach złączy.
- Jeśli doklejone kafle nachodzą na siebie przestrzennie, nie kombinujemy:
  każdy kafel ma swój lokalny układ, a ciągłość zapewnia graf torów i streaming
  (gracz w danej chwili widzi głównie kafel, na którym jest, i krawędzie sąsiednich).
  Do potwierdzenia z użytkownikiem.
- **Streaming**: ładowane są kafle w promieniu od graczy/pociągów. Logika torów
  całego świata (graf) jest zawsze w pamięci (jest lekka), a geometria i sceneria są
  doczytywane.
- **Format kafla**: **binarny, chunkowy, wersjonowany** (nagłówek + sekcje: tory,
  teren, sceneria, SRK, złącza). Zapisuje go edytor w grze, a gra ładuje go
  bezpośrednio, bez osobnego kroku „cook”. Każda sekcja ma numer wersji i migrację.
  Opcjonalny eksport do tekstu (JSON) tylko do debugowania i diffów.

## 4a. Sterowanie ruchem / SRK (pod dyżurnego ruchu)

- Kafel zawiera model SRK stacji: semafory i tarcze, zwrotnice z napędami
  (ręczne/mechaniczne/elektryczne), **przebiegi** (definiowane w edytorze),
  zależności (wykluczenia przebiegów, rygle), izolacje / kontrola niezajętości,
  wyjście na szlak.
- **Blokada liniowa** między stacjami przechodzi przez złącze: obie połówki szlaku
  należą do różnych kafli, więc blokada to obiekt świata spinający dwa złącza
  (stan: szlak wolny/zajęty, kierunek, pozwolenie).
- Dyżurny działa wyłącznie przez komendy (`SetRouteCommand`, `CancelRouteCommand`,
  `SetSignalCommand`, `GiveBlockCommand`…), tak samo jak maszynista.
- Na start (singleplayer) przebiegi może ustawiać prosty automat albo sam gracz z
  panelu. Pełny pulpit dyżurnego to późniejszy etap.

## 4b. Edytor w grze

- Edytor to **tryb gry**, nie osobny program: ten sam renderer, ta sama symulacja.
  Można przełączyć z edycji do jazdy i z powrotem bez restartu.
- Narzędzia: kładzenie torów (splajny z uchwytami, przyciąganie do końców,
  zwrotnice z biblioteki typów), profil i przechyłka, rzeźbienie terenu,
  stawianie obiektów (instancje), SRK (semafory, przebiegi), złącza.
- Każda operacja edytora to **komenda z undo/redo** (wzorzec Command), co przy
  okazji pozwoli kiedyś na wspólne edytowanie w multiplayerze.
- Walidacja kafla przed zapisem (tory bez dziur, złącza poprawne, przebiegi spójne).

## 5. Gracz

- Chodzenie, wsiadanie, siadanie w fotelu, wychodzenie: kontroler postaci
  (Jolt `CharacterVirtual`) w lokalnym układzie pojazdu, gdy gracz jest w pociągu
  (żeby się nie „ślizgał” przy ruszaniu), i w układzie kafla, gdy jest na zewnątrz.
- Interakcja z kabiną: raycast w kolidery elementów sterowania → komenda.
- Gracz nie potrzebuje rozbudowanej fizyki.

## 6. Pod multiplayer (już teraz)

- Serwer autorytatywny. Klient wysyła komendy, serwer odsyła migawki stanu.
- Symulacja nie korzysta z czasu rzeczywistego ani losowości bez ziarna:
  `te::Rng` z ziarnem w stanie świata, czas tylko jako numer ticku.
- Stan da się zserializować (save game = migawka; replay = migawka + strumień komend).
