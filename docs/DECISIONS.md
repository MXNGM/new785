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
