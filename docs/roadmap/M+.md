# M+: rzeczy do powrotu

Tu trafia to, czego nie dało się skończyć w etapie (brak danych, materiałów, decyzji albo testu
na Windows). Każdy wpis: co, dlaczego odłożone, czego trzeba, żeby wrócić. Przy starcie etapu
sprawdź, czy coś stąd do niego pasuje. Zrobione wpisy usuwaj (historia jest w `DONE.md`).
`BACKLOG.md` to inne rzeczy: duże tematy na później, nie resztki etapów.

## Z M4: dane SM42 (brak materiałów)
- **Prądnica jako osobny model** (napięcie, prąd, wzbudzenie), **osłabianie pola**, **charakterystyka F(v)**
  poza modelem moc/siła. Brak danych: potrzebna DTR / instrukcja obsługi SM42 (wrzuć do `docs/vehicles/`).
- **Trakcja wielokrotna** i **SHP**: jak wyżej, brak opisu układów.
- Weryfikacja wartości `ASSUMPTION` w `diesel.*` (rozruch, chłodzenie, termostaty) po dostaniu DTR.

## Z M4: profil i przechyłka
- Siły w łuku z niedoboru przechyłki (dziś tylko `maxCurveSpeed` do podglądu). Wróci razem z wykolejeniami
  (`BACKLOG.md`), bo bez nich nie ma skutku.
- Pochylenie pojazdów na rysunku (pudło jedzie poziomo na pochyleniu i przechyłce).
- Przechyłka w plikach `.stn` (rekord) i z OSM (OSM jej nie ma: ewentualnie z `maxspeed` + R).
- Łuki pionowe jako osobny obiekt (dziś pochylenie jest geometrią segmentu).

## Z M4: perony
- Undo dla peronów (dziś cofanie obejmuje tylko tor).

## Z M4: edytor (krok 6)
- **Skrzyżowania torów i rozjazdy krzyżowe (angielskie, Rkp/Rkpd).** Trzeba nowego typu węzła „crossing”
  w `TrackNetwork` (dwie pary końców, bez przełożenia) i jego obsługi w `advance`, zajętości i SRK,
  plus geometrii rozjazdów krzyżowych (brak danych: kąty i długości Rkp 190-1:9). Fizycznie pociągi się
  dziś nie zderzają na skrzyżowaniu, więc to głównie topologia, rysunek i zależności.
- **Klotoida (krzywe przejściowe).** Potrzebny konstruktor przybliżający klotoidę kilkoma krzywymi Béziera
  i nowe pole „długość krzywej przejściowej” w wpisywaniu liczbami. Odłożone: czas, a układ torów
  stacyjnych z rozjazdów jej nie potrzebuje.
- **Podkład** (schemat albo ortofotomapa jako tekstura na ziemi do odrysowania). Brak materiału: daj
  przykładowy plik (PNG/JPG + skala i punkt zaczepienia). Potrzebny prosty quad z teksturą w rendererze.
- **Obrotnica:** tor obrotowy jako obiekt z gwiazdą torów; import OSM ma ją zakładać zamiast przerywać tor.
  Potrzebny obiekt ruchomy w `TrackNetwork` (obracany segment, łączenia zmieniane komendą).
- **Ukresy dla innych rozstawów:** dziś 3,5 m dla 1435, dla reszty skalowane (`ASSUMPTION`, `station_layout.cpp`).
- **Długość użyteczna** odejmuje tylko ukresy; brak zapasu przy kozłach i sygnalizatorów (wróci w M10 SRK).
- **Połączenie torów i drabinka** działają na torach prostych i równoległych; na łukach odrzucane przez
  walidację (potrzebna geometria na łuku).
- Uchwyty: brak obrotu węzła/rozjazdu i zmiany kierunku stycznej; zmiana długości/promienia tylko dla
  odcinka z wolnym końcem.
- Wymiarowanie: brak miarki punkt-punkt i kątów; widok 2D to kamera ortograficzna nad 3D (schemat
  liniowy i eksport do PNG/PDF później).
- **Kozły z OSM** (`railway=buffer_stop`) i numery torów z OSM w generatorze: zrobić w M5
  (format `.stn` już ma rekordy `b` i `t`).

## Z M4: sprawdzenie na Windows
- Nowe narzędzia edytora (8 Numbers, 9 Handles, połączenie torów, drabinka, custom rozjazd, widok 2D F2,
  wymiary, ukresy) były testowane automatycznie i na screenshotach z Linuksa (clang, Mesa), nie na MSVC
  i nie myszką. Do przeklikania przez właściciela; błędy dopisywać tutaj.

## Z M5: sceneria w grze
- Edytor: „Save station (.stn)” nadpisuje plik stacji (tor, perony, sceneria, rekwizyty, strefy). Ponowne
  uruchomienie generatora te zmiany kasuje. Złącza, których tor zmieniono, są pomijane przy zapisie.
- Przejazd kolejowy: droga leży na y = 0,01, pod podsypką; asfalt nad torem do zrobienia.
- Brak LOD/billboardów drzew; brak widoku 60 FPS na GTX 960 (pomiar w Tracy na Windows).
- Drzewa z `tree_pack_1.1` i alpha-test nie były oglądane na ekranie (chmura bez nagłówków X11): sprawdzić skalę
  (`SCALE` w `tools/tree_pack.py`), orientację UV i krawędzie atlasu na dalekich mipach.
- Sceneria nie była oglądana na ekranie (chmura bez X11): obejrzeć `--station bedzin`, `dabrowa_gornicza`, `wroclaw_glowny`.
- Ustawienia wyglądu (`LookSettings`) zmienione suwakami nie zapisują się między uruchomieniami (domyślne = wartości
  właściciela z 2026-12-09).
- Wydajność: Wrocław Gł. ma ok. 6 tys. wywołań rysowania (osobna siatka na każdy odcinek toru i kawałek scenerii).
  Na GTX 960 trzeba scalić tory w siatki per kafel 256 m, jak scenerię.
- Licencje paczek `buildings.zip`, URBAN i Metro_PSX: w paczkach nie ma pliku licencji. Przed publikacją gry
  sprawdzić źródło (itch.io?) i dopisać autorów; tekstury są w `assets/mods/scenery/{buildings,platforms,track}/`.
- Budynki z multipoligonów OSM i budynki przecinające granicę wielokąta są pomijane (Wrocław: ok. 3 tys.).
- Złącza nie mają jeszcze etykiety w grze; ręczne stawianie złącza w edytorze do zrobienia (M6).

## Z M5: nowe stacje (2026-12-09)
- Majdan Królewski (z przystankiem Podlasek, linia 71) i Łowicz Przedmieście: wygenerowane, nie oglądane na ekranie.
  Wielokąty: `assets/osm/majdan_krolewski.geojson` (pas 300 m wzdłuż linii 71), `lowicz_przedmiescie.geojson` (prostokąt).
- Łowicz Przedmieście ma dwa złącza „Lowicz Glowny” (linie 531 i 532); do rozróżnienia, gdy powstanie Łowicz Główny.
- Nazwy złączy Majdanu i Łowicza (Huta Komorowska, Komorów Podmurynia, Łódź Kaliska, Bednary) są z mapy, nie sprawdzone
  z rozkładem; złącza sąsiadów muszą się zgadzać przy łączeniu kafli.

## Z M5.6: edytor osobno
- `785editor` i okno „New station from OSM” nie były oglądane na ekranie (chmura bez nagłówków X11, GLFW null) ani
  budowane MSVC: do przeklikania przez właściciela (`bar editor`).
- Scalanie przy regeneracji: zmieniony ręcznie tor blokuje nowy tor z OSM w całości (nie ma scalania pojedynczych
  odcinków, bo rekordy toru odwołują się do siebie numerami).
- Krok 4: zaznaczanie, przesuwanie i usuwanie budynków, dróg i drzew w edytorze oraz ręczne złącze.
- Rekordy `.stn` dla danych OpenRailwayMap (sygnały → M10, `maxspeed`, sieć trakcyjna, przejazdy): dane są w wyciągach,
  gra ich jeszcze nie używa.

## Na później: kreator świata (M6)
- Stacje mogą mieć różną liczbę torów szlakowych (np. 4), więc złącza sąsiednich kafli nie zawsze pasują.
  W kreatorze świata trzeba umieć połączyć takie kafle: ustawić je na mapie z odstępem, a tory w luce
  przeciągnąć jak spline, żeby się zeszły (prośba właściciela, 2026-12-09).

## Z M5: poprawki po teście (2026-12-09)
- Płoty z paczki: 4 modele (metalowy, plackard, ceglany, drewniany). Nie użyte: bramy, słupki końcowe, narożniki,
  sztachety, tynkowany mur, mur z kamienia (paczka w `all_fences.zip`; `tools/prop_pack.py` je spakuje). Ostatni
  odcinek płotu nie ma słupka na końcu. Płotów z modeli nie oglądano na ekranie (chmura bez X11).
- Strefy roślinności: tylko drzewa. Krzewów i wysokiej trawy brak (nie ma modeli). Drzewa stref nie omijają
  płotów i rekwizytów; nie przeliczają się po edycji toru (dopiero po zmianie strefy albo wczytaniu).
- Płoty tylko z OSM (barrier=fence/wall); płot wzdłuż torów bez danych OSM nie jest stawiany (ryzyko przecięcia dróg i peronów).
- Dachy, płoty, rekwizyty i trawa dookoła stacji nie były oglądane na ekranie (chmura bez X11).
- M7: `assets/models/humanoid/Humanoid.fbx` (+ `Overlapping.png`, `NonOverlapping.png`): bazowy model człowieka
  od właściciela na postać gracza; trzeba go przekonwertować (FBX nie jest wczytywany przez grę).
- Paczki szumów SBS (CC0): w repo tylko `scenery/noise.dds` (Perlin_02); reszta paczki poza repo.
- Pojazdy `.785m`: tekstury malowań są 2048x2048 BC3 (5,5 MB każda), do zmniejszenia pod PSX/GTX 960 (128–256 px).
- Pojazdy `.785m`: brak animacji (koła, wózki, sprzęgi `coupler*_on/_off`, węże `pneumatic*`: rysowany jest wariant `_off`), brak LOD, mapy normalnych tylko kopiowane, brak wyboru malowania w launcherze (używane pierwsze z `skins.txt`), kabina `*_kabina.e3d` i wnętrze nieimportowane.
- Fizyka z `.fiz` (MaSzyna): ręcznie poprawiony `sm42.veh` (siła pociągowa 228 kN, MBF 85 kN, MaxBP 4 bar, Bd 7.524, Cx 0.2·W·H); brak automatycznego `.fiz` → `.veh`, nieużyte: tabele `WWList`/`MotorParamTable`, `BuffCoupl`, wysokość 4.285 m, średnica koła 1.1 m.
- Dźwięki skopiowane do `model/sounds/` (z `.mmd`/`.inc`), gra ich jeszcze nie odtwarza (brak biblioteki audio).
- F3: tylko sterowanie lokomotywą; kliknięcia w model kabiny 3D (`*_kabina.e3d`) to osobny etap. Wybór malowania jest tylko kosmetyczny (nie w komendach/sieci).
- Światła pojazdu bez oświetlenia terenu (tylko świecące części); sygnały górne i inne konfiguracje świateł (Pc1, Pc2, manewrowe).
- Licencja modeli MaSzyny przed publikacją modów.
