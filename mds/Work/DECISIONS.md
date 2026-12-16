# Dziennik decyzji

Nowe decyzje dopisuj na końcu tabeli.

| Data | Decyzja | Powód |
|---|---|---|
| 2026-12-09 | C++20, MSVC (VS 2022), CMake + presety, FetchContent | narzędzia użytkownika, prosty build |
| 2026-12-09 | OpenGL 4.5 DSA za interfejsem RHI w stylu Vulkana | szybki start, łatwy port na Vulkan |
| 2026-12-09 | Pociągi fizyczne wzdłuż splajnu toru (1D), nie jako bryły 3D | realizm, stabilność, wydajność, determinizm |
| 2026-12-09 | Stały krok 60 Hz, podsystemy wielotaktowe | wydajność, pod multiplayer |
| 2026-12-09 | Wszystkie zmiany stanu przez komendy | multiplayer, replay, testy, undo w edytorze |
| 2026-12-09 | Pozycje świata w double, render względem kamery, reversed-Z | kafle do 10×10 km |
| 2026-12-09 | Świat z kafli-stacji ze złączami w połowie szlaku | modularne mapy w stylu TD2 |
| 2026-12-09 | Jolt tylko dla gracza i swobodnych obiektów | pociągi mają własną fizykę |
| 2026-12-09 | Kompilacja pod AVX (bez AVX2/FMA) | Xeon E5-1650 v1 |
| 2026-12-09 | Tekstury tylko jako DDS kompresowane offline (`texcook`), domyślnie BC1 | min. VRAM i czas ładowania, GTX 960 2 GB |
| 2026-12-09 | Wierzchołek GPU 20 B (float3 poz., normalna 10:10:10:2, UV half2) | pamięć i przepustowość |
| 2026-12-09 | Grafika prosta, low-poly; budżet: gra < 1 GB RAM, < 1.5 GB VRAM | wymagania użytkownika: działa na 2 GB / GTX 960 |
| 2026-12-09 | Plik kafla: binarny, sekcje fourcc+wersja+rozmiar, nieznane pomijane | zgodność w przód, edytor w grze |
| 2026-12-09 | Undo edytora = migawki zserializowanego toru (bez LUT), limit 64 | prosto i mało RAM |
| 2026-12-09 | Komendy edytora niosą pozycje, nie id | odporne na przenumerowanie, pod MP |
| 2026-12-09 | Rozjazdy zależne od rozstawu (Rz 190-1:9 dla 1435) | stacje normalnotorowe (Będzin Łagisza) |
| 2026-12-09 | Stacje tylko jako pliki danych (`.stn`), nie w kodzie | nowa stacja = nowy plik, bez kompilacji |
| 2026-12-09 | Dynamika składu: łańcuch 1D, niejawny Euler + trójdiagonalny solver, opory dysypatywne osobno (nie odwracają ruchu) | stabilność przy sztywnych sprzęgach, tanio |
| 2026-12-09 | Hamulec = symulacja ciśnień (nie „procent hamowania”), typ kranu/rozrządu per pojazd | realizm (FV4a działa jak FV4a), różne lokomotywy |
| 2026-12-09 | Na razie pojazd = klocek testowy, bez modelu WLs150 | decyzja użytkownika: najpierw mechanika |
| 2026-12-09 | cgltf v1.15, stb (image, image_write, dxt) | import modeli, narzędzia |
| 2026-12-09 | Minimum GPU: GTX 960 2 GB, VRAM ≤ 1.5 GB, tekstury BC, presety | szeroka dostępność |
| 2026-12-09 | Rozstaw 785 mm na start, rozstaw jako parametr | decyzja użytkownika |
| 2026-12-09 | Pierwsza lokomotywa: WLs150 (Lyd2) | decyzja użytkownika |
| 2026-12-09 | Rola dyżurnego ruchu w MP, SRK w kaflu stacji | decyzja użytkownika |
| 2026-12-09 | Kabina: myszka na elementy 3D + bindy klawiszowe | decyzja użytkownika |
| 2026-12-09 | Edytor stacji wbudowany w grę, format kafla binarny i wersjonowany | decyzja użytkownika, szybkie ładowanie |
| 2026-12-09 | UI: Dear ImGui ze stylem gry (edytor, menu), własny HUD później | prostota, jedno UI do edytora i gry |
| 2026-12-09 | Wersje: GLFW 3.4, GLM 1.0.3, ImGui v1.93.1-docking, Tracy v0.15.0, doctest 2.4.12; glad2 (GL 4.6 core) wygenerowany do `third_party/glad` | przypięte tagi, build bez Pythona |
| 2026-12-09 | Generator CMake: Visual Studio 17 2022 (multi-config) | działa bez środowiska vcvars |
| 2026-12-09 | Repo: `new-785` (nazwa robocza), stare `MXNGM/785mm` nietknięte | decyzja użytkownika |
| 2026-12-09 | Teraz tylko 1435 mm; 785 zamrożony (kod zostaje, gra go nie wczytuje); rozstaw dalej parametrem, docelowo dowolny | decyzja użytkownika |
| 2026-12-09 | Roadmapa: przegląd `ROADMAP.md` dla właściciela, etapy M4–M10 w osobnych plikach `docs/roadmap/`, Claude czyta HANDOFF + plik bieżącego etapu | porządek, mniej tokenów na starcie |
| 2026-12-09 | Kolejność: M4 normalny tor, M5 generator stacji, M6 świat z kafli, M7 gracz i kabina, M8 GUI, M9 SCS-1, M10 SRK | decyzja użytkownika |
| 2026-12-09 | Dane techniczne SM42 i Eaos szuka Claude w internecie, źródła w `docs/vehicles/` | właściciel nie ma dokumentacji |
| 2026-12-09 | Wagony na start: węglarki Eaos | decyzja użytkownika |
| 2026-12-09 | Generator stacji: strona HTML (wielokąt na mapie) + skrypt Python w `tools/`; sceneria z OSM (lasy, budynki-klocki, drogi-asfalt), teren płaski | decyzja użytkownika, najszybsza droga |
| 2026-12-09 | Mapa wysokości odłożona do „Kiedyś” | decyzja użytkownika |
| 2026-12-09 | Kafel = stacja z kawałkiem szlaku; standardowe złącza (1 lub 2 tory, stałe międzytorze, płaski pas); przejazd przez złącze jak portal; plik świata = kafle + połączenia (też dla serwerów MP) | modularny świat w stylu TD2, decyzja użytkownika |
| 2026-12-09 | Menu główne w grze (ImGui), nie osobny launcher | jedno exe, wspólne UI, później „Połącz z serwerem” w tym samym menu |
| 2026-12-09 | Stacje testowe: Będzin i Dąbrowa Górnicza; Łazy usunięte z planów | decyzja użytkownika |
| 2026-12-09 | Gra wczytuje tylko 1435 mm, do odwołania; rozstaw to flaga stacji (gracz docelowo zrobi dowolny, np. 670 mm) | decyzja użytkownika |
| 2026-12-09 | Mody: gra bez modów jest pusta, pojazdy (nawet bazowe SM42, Eaos) to mody w `assets/mods/`; później paczki modeli, na końcu skrypty | decyzja użytkownika |
| 2026-12-09 | Obrotnice przeniesione z BACKLOG do M4 (edytor); wykolejenia i uszkodzenia zderzeniowe, rozwinięta przyczepność w BACKLOG | decyzja użytkownika |
| 2026-12-09 | Dźwięk i multiplayer później, ale kod ma być na nie gotowy | decyzja użytkownika |
| 2026-12-09 | Lista rozstawów w `te/rail/supported_gauges.hpp`; bramki w grze (stacje, mapy, pojazdy, edytor), silnik bez ograniczeń | M4 krok 1 |
| 2026-12-09 | Rozstaw: na stację/tor wjeżdża tylko tabor tego samego rozstawu, tabor sprzęga się tylko z taborem tego rozstawu, kafle łączą się tylko ze stacjami o tym samym rozstawie | decyzja użytkownika |
| 2026-12-09 | Po każdym zrobionym kroku Claude podaje komendę do odpalenia 785.exe | decyzja użytkownika |
| 2026-12-09 | Brakujące dane pojazdów zgadujemy (`ASSUMPTION`) i lecimy dalej; poprawiamy po research skillem | decyzja użytkownika |
| 2026-12-09 | Silnik spalinowo-elektryczny jako POD + jedna funkcja kroku (`stepDiesel`), część termiczna 10 Hz; lokomotywy bez `diesel.present` bez zmian | pragmatyczny framework zamiast ogólnych domen |
| 2026-12-09 | Przechyłka to atrybut segmentu (rampa liniowa), format toru v3; pochylenie zostaje w geometrii 3D toru | M4 krok 4 |
| 2026-12-09 | Perony: dane w `te/world/platform.hpp`, sekcja `PLAT` w `.785t`, stan w `DemoSim`, zmiany komendami, bez undo | M4 krok 5 |
| 2026-12-09 | Komendy w kolejce muszą być trywialnie kopiowalne (sieć): zbiory w komendach to tablice o stałym rozmiarze (wklejanie: 64 segmenty) | `CommandQueue` tego wymaga |
| 2026-12-09 | Czuwak SM42 domyślnie wyłączony, włączany przełącznikiem (60 s, Spacja) | wygoda testów, prawdziwy nie wyłącza się |
| 2026-12-09 | Mody bez manifestów: `assets/mods/vehicles`, `mods/stations`, `mods/tracks` (prefaby rozjazdów), `mods/consists`; szukanie w podfolderach do 5 poziomów | decyzja właściciela |
| 2026-12-09 | Rozjazdy to prefaby z modów plus „custom” (R, 1:n) z zapisem do `mods/tracks/user.txt`; komenda niesie geometrię (R, kąt), nie indeks listy | decyzja właściciela; komendy niezależne od zestawu modów |
| 2026-12-09 | Format toru v4: numer toru i kozły w segmencie; w `.stn` rekordy `t` (numer) i `b` (kozioł) | M4 krok 6 |
| 2026-12-09 | Ukres: 3,5 m między osiami dla 1435, inne rozstawy skalowane (`ASSUMPTION`); długość użyteczna = tor minus odcinki do ukresów | M4 krok 6 |
| 2026-12-09 | Złożone edycje (połączenie torów, drabinka, uchwyty) cofają się same, jeśli dodają błędy walidacji | bezpieczny edytor |
| 2026-12-09 | Widok 2D = kamera ortograficzna (reversed-Z) nad sceną 3D, nie osobny renderer schematu | najtaniej, ten sam edytor |
| 2026-12-09 | `docs/roadmap/M+.md`: resztki etapów, których nie da się skończyć (brak danych/materiałów/testu); `BACKLOG.md` zostaje na duże tematy | decyzja właściciela |
| 2026-12-09 | Testy gry: `tests/editor_tests.cpp` kompiluje `game/src/demo_sim.cpp` i `demo_track.cpp` do `te_tests` | komendy edytora testowane bez okna |
| 2026-12-09 | Launcher to tymczasowy ekran ImGui w `785.exe`; zastąpi go menu z M6 / GUI z M8 | szybko grywalne bez czekania na menu |
| 2026-12-09 | Scenariusz to tekstowy `.scn` w `te::world` (`scenario_file.hpp`) | prosty, czytelny, do testów i edycji ręcznej |
| 2026-12-09 | Pozycja składu w scenariuszu to id segmentu + `s` | stabilna, dopóki stacja się nie zmienia |
| 2026-12-09 | Sceneria `.stn` (M5): teren na y = 0, główka szyny 0,45 nad nim (tory generatora w 12-liczbowych `s`); trawa `assets/mods/scenery/grass.dds` (z `tools/make_grass.py` + texcook), drzewa/budynki/drogi z jednej tekstury-palety 16×1 | jeden materiał, mało draw calli; tekstura trawy do podmiany jak mod |
| 2026-12-09 | Siatki scenerii scalane w kawałki 256 m (wierzchołki względem rogu kawałka), UV trawy liczone od komórki 64 m; drzewa instancjonowane, rysowane do 0,5 × drawDistance (`createInstanceSet(..., distanceScale)`) | precyzja floatów i half-UV, budżet GTX 960 (Low: drzewa do 750 m) |
| 2026-12-09 | Generator M5 pisze rozszerzony tekstowy `.stn` (rekordy `ground`, `road`, `bld`, `tree`, `c`), nie `.785t` | jeden format stacji, czytelny, round trip w `formatStationFile`; binarny kafel dopiero, gdy rozmiar zacznie przeszkadzać |
| 2026-12-09 | Złącze: 1 lub 2 tory proste 50 m, międzytorze 4,0 m (Dz.U. 2014 poz. 867, § 30 ust. 2: rozstaw torów linii dwutorowej ≥ 4 m), pas terenu 30 m bez scenerii; `te/world/connector.hpp`, sprawdzane `validateConnector` | dowolne dwa złącza tego samego typu do siebie pasują |
| 2026-12-09 | Na granicy wielokąta tory bocznicowe (`service=yard/siding/spur`) kończą się kozłem; szeroki wyjazd z wielu torów głównych dzielony na złącza z par sąsiednich torów | standard złącza ma 1–2 tory (np. Wrocław Gł. wschód) |
| 2026-12-09 | Nazwa złącza: `properties.exits` w GeoJSON wielokąta lub `--exit-name KIER=Nazwa` (też `KIER:linia`), inaczej najbliższa stacja w tym kierunku, inaczej „kierunek linia N” | w danych z jednego bboxa zwykle brak stacji sąsiednich |
| 2026-12-09 | Strona do rysowania wielokąta (`tools/station_generator/index.html`) bez Leaflet: własna mapa w czystym JS na kafelkach OSM | bez nowej zależności |
| 2026-12-09 | Wielokąty testowych stacji i surowe dane OSM w `assets/osm/` (`*.geojson`, `*.json.gz`); Będzin i Dąbrowa Górnicza mają wspólną krawędź na lon 19.163, więc ich złącza leżą w tym samym miejscu | test M5 „złącza na wspólnym szlaku pasują”, powtarzalne generowanie |
| 2026-12-09 | **Styl graficzny gry: PSX** (wygląd jak gry z PlayStation 1): low-poly, tekstury małej rozdzielczości (≤ 128 px, trawa 64 px), proste kolory, bez efektów postprocessu typu bloom/SSAO | decyzja właściciela; tanie w budżecie GTX 960 |
| 2026-12-09 | Edytor stacji będzie osobnym programem (`785editor`), z generatorem OSM w środku (M5.6); gra tylko wczytuje stacje | decyzja właściciela; plan w `roadmap/M5.6-edytor-osobno.md` |
| 2026-12-09 | Generator stacji w edytorze (M5.6) przepisany na C++; `tools/station_gen.py` zostaje jako wzorzec i test porównawczy | decyzja właściciela: edytor ma działać bez Pythona |
| 2026-12-09 | Drzewa scenerii z paczki `tree_pack_1.1` (28 letnich modeli: pień + krzyżowe karty z alfą) w jednym atlasie BC3 1024×512 (`mods/scenery/trees/`, `tools/tree_pack.py`, własny tekstowy `trees.txt`); model, obrót, rozmiar i odcień z pozycji i stałego seedu 785 w grze | decyzja właściciela: „losowo, ale co wczytanie tak samo”; bez nowej zależności (FBX i PNG czytane w Pythonie), jeden materiał na wszystkie drzewa |
| 2026-12-09 | `mesh.frag`: alpha-test (`a < 0.5` → discard) dla kart drzew | najtańsza przezroczystość bez sortowania, pasuje do PSX |
| 2026-12-09 | Usunięte testowe pole 202 500 zielonych klocków i presety kamery `boxes`/`far` | zasłaniały stacje (decyzja właściciela) |
| 2026-12-09 | Klawisz N: numery torów i rozjazdów w trybie gry (domyślnie ukryte, w edytorze zawsze); M: mapa po kolei pusto → minimapa → pełna mapa | prośba właściciela |
| 2026-12-09 | Renderer PSX (`PsxSettings`, domyślnie włączony): scena w 480 liniach skalowana bez filtrowania, snap wierzchołków do siatki pikseli, UV w 35% afiniczne, tekstury „nearest” (mipy zostają), oświetlenie i mgła per wierzchołek, mgła liniowa 350–2600 m, kolor 15-bit (32 poziomy) z ditherem Bayera 4×4; suwaki w panelu Render, `--no-psx` wyłącza | styl PSX właściciela; tańsze na GTX 960 |
| 2026-12-09 | Tekstury scenerii z paczek właściciela przez `tools/psx_textures.py` (Pillow, tylko narzędzie): fasady z atlasu `buildings.zip` (8 stylów, 3 m przęsło × piętro, styl z hasza obrysu = ten sam przy każdym wczytaniu), dach i boki peronu z URBAN, peron i tory z Metro_PSX (bez modeli pociągu metra). Modele z `buildings.zip` nie pasują do obrysów OSM, więc nieużyte | budynki z OSM mają dowolne obrysy |
| 2026-12-09 | Dachy dwuspadowe: rekord `house height roof ...` w `.stn`; generator daje go małym (≤ 400 m², ≤ 12 m), prawie prostokątnym budynkom mieszkalnym, kalenica wzdłuż dłuższego boku, spadek 35° | prośba właściciela; jeden rekord, gra liczy kalenicę sama |
| 2026-12-09 | Płoty: rekord `fence kind ...` (0 siatka z alfą, 1 betonowe przęsła), proceduralne low-poly; dane z osobnych `assets/osm/*_barriers.json.gz` | paczka płotów od właściciela doszła pusta; modele z paczki podmienią proceduralne |
| 2026-12-09 | Rekwizyty (props): `mods/scenery/props/<nazwa>/<nazwa>.glb` + `.dds` (z `tools/prop_pack.py`, paczka PSX-Waste), rekord `prop model x z yaw`; trzymane w symulacji, edytor stawia/usuwa komendami (narzędzie 0) | treść jako mody, zmiany stanu przez komendy (multiplayer) |
| 2026-12-09 | Perony z OSM obracane wzdłuż najbliższego toru (kawałki > 35° w poprzek odrzucane), boki obrysu parowane najbliższym punktem | krzywe, „odlatujące” kawałki peronów na zrzutach właściciela |
| 2026-12-09 | Trawa dookoła stacji: płaszczyzna 600 m szerzej niż wielokąt, 0,3 m niżej | kafel nie kończy się pustką |
| 2026-12-09 | F2 w trybie gry: pulpit nastaw (nastawnik, nawrotnik, krany, ZG/PG/CH, obroty); w edytorze F2 dalej = widok 2D | prośba właściciela, bez kolizji klawiszy |
| 2026-12-09 | Mapa (M): przeciąganie lewym, kółko = zoom, przycisk powrotu na pociąg / środek stacji | prośba właściciela |
| 2026-12-09 | Wygląd zmieniony po teście właściciela: nie „fake PSX”, tylko późne PS1/PS2 i ok. 2005 (`LookSettings`): oświetlenie Gouraud (ciepłe słońce, ambient z nieba i od ziemi), gradient nieba z mgłą-zamgleniem w kolorze horyzontu, bloom w 1/4 rozdzielczości (5 przejść), ciepły grading, mniejsze nasycenie, kolor 15-bit z ditherem zostaje. Bez pikselizacji ekranu i bez affine UV (pływało); vertex snap, tekstury bez filtrowania i 480 linii tylko jako opcje (`--ps1`) | decyzja właściciela |
| 2026-12-09 | Tory: wierzch podsypki ma namalowane podkłady (`track/bed.dds`, 4 na powtórzenie, zgrane z podkładami 3D), podkłady 3D tylko do 4% zasięgu rysowania | koniec mory na torach z daleka, mniej instancji |
| 2026-12-09 | Ziemia: szum makro w przestrzeni świata (Perlin z paczki SBS, CC0, okresy 62,5 i 250 m dzielą 1000 m) w materiałach z `MaterialDesc::macro`; drogi z tekstury 4-pasmowej (≥ 8 m), 2-pasmowej (górna połowa, ≥ 5 m), węższe bez linii | widoczne kafelkowanie trawy, drogi nie pasowały |
| 2026-12-09 | Domyślny wygląd = ustawienia właściciela z gry (ekspozycja 0,829, nasycenie 0,753, słońce 1,003, ambient 0,49, bez mgły, bloom 0,183, próg 0,9, ciepło 0,25, 32 poziomy, dither 0,861). Drogi: warstwy wysokości wg klasy (szersze nad węższymi) + 2 mm między drogami, węższe niż 2,5 m to ścieżki z płyt chodnikowych, 2,5–5 m asfalt bez linii | decyzja właściciela; koniec z-fightingu dróg |
| 2026-12-09 | Płoty z modeli właściciela (`mods/scenery/fences/fences.txt`: rodzaj → model i odcinek X): 0 siatka, 1 plackard, 2 cegła, 3 drewno; model powtarzany i rozciągany wzdłuż płotu (instancje). Bez tagów: drewno przy domach, mur przy torach beton, inny mur cegła. Brak modelu = płot proceduralny | paczka `all_fences.zip` |
| 2026-12-09 | Strefy roślinności (`veg gęstość punkty`, drzewa/ha, 0 = polana). Drzewa liczy gra z hasha siatki świata (stałe co wczytanie), z odstępem od torów, peronów, dróg i budynków; późniejsza strefa wygrywa. Generator: cały kafel 10/ha, lasy 250/ha, polany na polach, wodzie, przemyśle, boiskach i złączach. Edytor: narzędzie „-” (rysuj, gęstość, usuń) i zapis stacji do `.stn` | prośba właściciela: puste place, strefy w edytorze |
| 2026-12-09 | Launcher: nazwane konfiguracje (mapa, składy, ustawienie) w `mods/scenarios/configs/<nazwa>.scn` (format scenariusza), poza gitem | prośba właściciela |
| 2026-12-09 | Perony z generatora: kawałki jednego peronu dostają wspólną szerokość i odległość krawędzi od jednego toru (mediana, min. 1,75 m) i łączą się koniec w koniec; z dwóch kopii tego samego peronu w OSM zostaje dłuższa. Zwężenie zostaje tylko tam, gdzie tor po drugiej stronie podchodzi bliżej | schodki i przesunięcia na łączeniach (zrzut właściciela) |
| 2026-12-09 | Płoty w symulacji (komendy `AddFenceCommand`/`DeleteFenceCommand`), w edytorze narzędzie „=”: klikasz kolejne słupki łamanej, drugi klik w ostatni punkt albo Enter kończy | prośba właściciela |
| 2026-12-09 | M5.6: edytor to osobny exe `785editor` na wspólnej bibliotece `game785_common` (cały `game/src` poza `main.cpp`); pliki nie zmieniły miejsca, `--editor` w grze zostaje do debugowania | bez przenoszenia plików, bez konfliktów z równoległą pracą nad edytorem |
| 2026-12-09 | Generator stacji w C++ (`te::osm`, `engine/osm`): gzip przez inflate z stb_image (już w projekcie), własny parser JSON; `station_gen.py` zostaje wzorcem, test zgodności `tests/test_station_gen_cpp.py`. Losowanie rekwizytów i wariantów drzew własnym generatorem (nie da się powtórzyć `random` z Pythona) | decyzja właściciela; zero nowych zależności |
| 2026-12-09 | Mapa w oknie generatora rysowana z danych OSM (wektorowo, ImGui), nie z kafelków; edytor nie pobiera danych (brak klienta HTTP), daje zapytanie Overpass do skopiowania | bez nowej zależności sieciowej; działa offline |
| 2026-12-09 | Regeneracja: `<stacja>.stn.gen` = ostatnia generacja; scalanie trójstronne po liniach (sceneria, perony), tor w całości (ręcznie zmieniony tor wygrywa); stare stacje bez `.gen` → `.stn.bak` | ręczne poprawki nie giną przy ponownym generowaniu |
| 2026-12-09 | Praca na gałęzi `dev`: Claude commituje i pushuje do `dev` sam, do `main` tylko za zgodą właściciela. Launcher ma przyciski „Edytor” i „Generator” (uruchamiają `785editor.exe`, generator z `--generator`) | prośba właściciela |
| 2026-12-09 | M6.5: generator z prawdziwą mapą (podkład z kafelków OSM, wiele wielokątów) i złącza przez klik w koniec toru zamiast wpisywania nazw; podkład z kafelków wymaga klienta HTTP, czyli nowej zależności (najpierw pytanie) | prośba właściciela |
| 2026-12-09 | Sceneria przy torach: druty (`wire`) rysowane jako cienkie wstęgi, krzaki i kępy trawy liczone w grze ze stref roślinności (4x i 20x gęściej), pas lasu 40 m dookoła kafla dodawany w grze (nie w `.stn`); generator ma deterministyczne lampy/ławki/wiaty (bez generatora losowego), żeby Python i C++ dawały to samo | prośba właściciela |
| 2026-12-09 | Modele pojazdów: własny format `.785m` (geometria wypieczona w układ modelu, części scalone po materiale/lampie/wariancie), import E3D w C++ w grze (`te/assets/e3d_import.hpp`, przycisk „Importuj E3D” w launcherze, headless: `785.exe --import-e3d <e3d> <vehicles>/<nazwa> [skin=numer,...]`). Python (`tools/blender`) tylko jako opcjonalne narzędzie, gra i import go nie wymagają. UV z E3D bez odwracania (v=0 u góry, jak w DDS) | prośba właściciela; sprawdzone na SM42 |
| 2026-12-09 | Pojazd to folder `assets/mods/vehicles/<nazwa>/`: `<nazwa>.veh` + `model/` (`model.785m`, `tex/`, `skins/`, `skins.txt` = malowanie i numer wpisany przez gracza, `normals/`). `.veh` bez modelu = prostopadłościan. Nazwę i numery malowań wpisuje gracz; malowania można dodać do istniejącego pojazdu (zakładka „Dodaj malowanie”) | prośba właściciela |
| 2026-12-09 | Usunięte stare pojazdy (Lxd2, WLs150, wagony 785, 2 wagony 1435); zostały SM42 i jeden wagon `430wa`. Wbudowane definicje w C++ zostają dla testów, gra rejestruje z nich tylko `sm42`. Tory 785 mm nie mają teraz pociągu | prośba właściciela |
| 2026-12-09 | Reflektory: klawisz L (komenda `SetLightsCommand`): 0 wyłączone, 1 dwa dolne białe z przodu + czerwone z tyłu, 2 trzy białe. Części `headlampEP_on/_off`, `endsignalEP_on` z E3D, świecą jako emissive (bez światła dynamicznego, `--lights N` do zrzutów) | prośba właściciela |
| 2026-12-09 | Roadmapy od nowa: `NOW.md`, `T0`–`T10`, `Tbd.md`, `CD.md`, `DONE.md` (zamiast M*.md, M+.md, BACKLOG.md); zwięźle | decyzja właściciela |
| 2026-12-09 | miniaudio (dźwięk pojazdów) zatwierdzone | zgoda właściciela |
| 2026-12-09 | Usunięte z gry: kępy trawy, krzaki z `psx_models`, sieć trakcyjna, lampy peronowe; gęstość krzaków ×20, drzew ×10 | decyzja właściciela (styl PSX) |
| 2026-12-09 | SM42: 11 pozycji jazdy, -1..-5 = hamulec dodatkowy na nastawniku (`brake_notches`, tylko w `sm42.veh`) | decyzja właściciela, DSU (H14E6 z wału nastawnika) |
| 2026-12-10 | Niebo: equirect z paczki Soft Skies (CC0), mgła i słońce z `sky.txt`, promienie słońca w tonemapie | decyzja właściciela (cieplejsza gra, skybox) |
| 2026-12-10 | Import pojazdu domyślnie automatyczny (wszystkie malowania, `.veh` z `.fiz`), ręczny jako opcja | decyzja właściciela |
| 2026-12-10 | Dźwięków nie dobierać z innych pojazdów ani automatycznie; TbdAudio wstrzymane | decyzja właściciela |
| 2026-12-10 | Pojazd = cały folder MaSzyny: `.mmd` = wariant modelu, `skins.txt`: `stem<TAB>numer<TAB>wariant<TAB>plik`; slot wymiennej tekstury w bajcie `skin` `.785m` (0 = brak, 1..4) | prośba właściciela (np. ST44 z trzema trąbkami) |
| 2026-12-10 | Trawa wraca: kępki z Retro Nature Pack na całym terenie stacji, tylko w 70 m wokół kamery; krzaki z tej paczki zamiast `tree_pack` | prośba właściciela |
| 2026-12-10 | Bez wiat peronowych, bez pasa lasu wokół stacji, roślinność tylko na terenie stacji; podkłady 3D bez limitu odległości; trawa płatami do 200 m | decyzja właściciela |
| 2026-12-10 | Regeneracja: tor scalany per odcinek po geometrii (1 cm); złącza, zwrotnice, kozły z bieżącego pliku najpierw; gdy wynik się nie waliduje → stary tryb (bieżący tor w całości) | ręczne poprawki toru nie blokują nowych danych z OSM |
| 2026-12-11 | Modele SM42 i 430Wa (`model/`) w repo, reszta modeli MaSZyny lokalnie; wszystko z `dev` wypchnięte do `main` | decyzja właściciela |
| 2026-12-15 | Modele pojazdów (`model/`) poza repo i poza release (licencja MaSZyny); bez modelu pojazd jest bryłą. Release `v0.1.0-alpha`: exe + `assets/` z gita bez modeli. Stare gałęzie `claude/*` usunięte (kopia: `QC/backup_branches/*.bundle`) | prośba właściciela |
| 2026-12-15 | libcurl (FetchContent, `curl-8_11_1`, statycznie, HTTPS przez Schannel) do kafelków mapy w 785editor; tło: OSM standard i satelita Esri z przełącznikiem, pamięć na dysku `assets/osm/tiles/` (poza gitem) | decyzja właściciela |
| 2026-12-15 | Złącza stacji w kreatorze świata (T5), nie w generatorze (T4) | decyzja właściciela |
| 2026-12-15 | Świat: kafle ustawiane dowolnie, złącze do złącza (TD2), nie geografia; tory całego świata w symulacji od razu, doczytywana tylko sceneria (2,5 km / 3,5 km); zapis gry = scenariusz `.scn` ze składami i zwrotnicami | decyzja właściciela |

- 2026-12-16: każdy większy release ma wpis w `CHANGELOG.md` (i na stronie: repo `MXNGM/hoppe-org-pl`, plik `785/changelog.html`): co nowego, zrzuty ekranu, statystyki FPS i czasów wczytywania z tego samego testu.

| 2026-12-16 | Restrukturyzacja: korzeń 785/ = `.claude`, `cmake`, `Tools`, `Source` (kod, assets, third_party, CMakeLists), `build`, `mds` (Docs, Work, Plan, Marketing). Role DEV/PLAN/AD wybierane pierwszą wiadomością, flagi w nazwach plików, jeden agent naraz | decyzja właściciela |
| 2026-12-16 | Wersjonowanie X.Y.Z+litera (NPM); pierwsze wydanie w nowym schemacie to v1.0.0 (prerelease) | decyzja właściciela |
| 2026-12-16 | Chunk 512 m, sektor 2048 m (4x4), łączenie geograficzne, nowy format `.stn2` z konwerterem, LOD (ldc/lds/ldl) w S7 z histerezą, zip czytany do pamięci (miniz do zatwierdzenia) | decyzja właściciela |
| 2026-12-16 | Gałęzie: `dev` (wszystko), `main` (bez .claude i mds), `remote-m` (pełna kopia); snapshoty z `Tools/publish.ps1`. Modele i tekstury pociągów nie trafiają na żadną gałąź | decyzja właściciela |
| 2026-12-16 | `build/release/` = gotowa do uruchomienia gra + narzędzia Python (`Tools/package.ps1`) | decyzja właściciela |
