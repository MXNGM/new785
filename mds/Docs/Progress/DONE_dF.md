# DONE: archiwum zrobionych rzeczy

Nie czytaj na starcie. Dopisuj tu krótko (1–3 linie) każdą skończoną rzecz z NOW/T*. Historia M0–M5 niżej.

## M0: Fundament ✅ (2026-12-09)
Cel: puste okno z pętlą gry, które się buduje jednym poleceniem.
- CMake + `CMakePresets.json` (debug / release / profile / asan), opcje MSVC (`/arch:AVX`).
- Zależności przez FetchContent: GLFW, glad2, GLM, Dear ImGui, Tracy, doctest.
- `core/`: log, asercje, `Handle<T>`, arena per klatka, zegar.
- `platform/`: okno, input (klawiatura, mysz), mapowanie inputu na akcje (bindy).
- Pętla gry: **stały krok 60 Hz** + render z interpolacją, licznik FPS/TPS w ImGui.
- Kolejka komend (szkielet) i pierwszy test jednostkowy.
**Gotowe, gdy:** okno z nakładką ImGui pokazuje stabilne 60 TPS, a Tracy widzi tick i klatkę.

## M1: RHI i renderer podstawowy ✅ (2026-12-09)
- ✅ Interfejs `te::rhi` + backend GL 4.5 (DSA, debug output, fence'y, ring transient, liczenie VRAM).
- ✅ Reversed-Z, depth 0..1, render względem kamery (test: markery 9 km).
- ✅ Kamera swobodna (fly), siatka podłogi, debug draw (linie), HDR + tonemap.
- ✅ Instancing z cullingiem chunków, presety jakości (szkielet), hot reload shaderów.
- ✅ `--screenshot/--camera/--frames/--no-vsync` do testów wizualnych.
- ✅ glTF (cgltf, transformacje wpieczone, 1 część = 1 materiał), wierzchołki 20 B, tekstury DDS (BC1/3/4/5) z mipami, materiały (albedo × kolor).
- ✅ `texcook` (PNG → DDS offline), licznik RAM procesu.
- Pomiar: cała gra ~130 MB RAM.
- Pomiar (RTX 2060, 1600×900, bez vsync): 170k instancji, 202 draw calle, ~667 FPS, render CPU ~1.2 ms.
**Gotowe, gdy:** scena z kilkuset tysiącami instancji (np. podkładów) trzyma 60 FPS
i mieści się w 1.5 GB VRAM.

## M2: Tory + edytor torów ✅ (2026-12-09, bez przechyłki)
- ✅ Moduł `rail`: krzywa Béziera z LUT długości łuku (API po `s`, wymienialne na klotoidy),
  graf (złącza, zwrotnice), `advance(pos, ds)` przez zwrotnice i odwrócone odcinki, `validate()`.
- ✅ Geometria: szyny i podsypka wyciągane po krzywej (wierzchołki względem początku odcinka),
  podkłady instancjonowane co 0,7 m. Pętla demo 1409 m z mijanką: 22 siatki, 2008 podkładów.
- ✅ Klocek testowy jeździ po grafie (oś sztywna: korpus wzdłuż cięciwy między osiami),
  zwrotnice przez komendę `SetSwitchCommand` (klawisze 1/2), kamera śledząca (C).
- ✅ Edytor w grze (Tab): kładzenie (łuk styczny / prosto / łączenie końców, limity R 25/40 m),
  zwrotnice (R 60 m, 20 m), usuwanie, undo/redo przez komendy (migawki zserializowanego toru).
- ✅ Plik kafla `.785t` v1 (moduł `world`): sekcje z fourcc, nieznane pomijane, zapis atomowy.
- ✅ Pojazd zakotwiczony geometrycznie (`TrackAnchor`), przeżywa edycje. Zwrotnica zajęta
  przez pojazd jest zablokowana, a najazd od strony gałęzi na źle ustawioną zwrotnicę ją rozpruwa
  (przestawia).
- ✅ Rozjazdy wg rozstawu: Rz 190-1:9 (1435 mm), R 60 (785 mm). Edytor: wybór rozstawu, tryb
  „Precise” (G: długość 1 m, R co 5 m, kierunek co 0,5°), dodawanie odcinka z liczb (długość/R).
- ✅ Stacje jako dane: `assets/stations/*.stn` (`te::world::StationFile`: odczyt + zapis, wysokości, rozstaw,
  perony), gra sama je listuje (przyciski w panelu, `--station <nazwa>`). Będzin Łagisza wyeksportowany
  z dawnego kodu do `bedzin_lagisza.stn`, kod stacji usunięty.
- ✅ Częstochowa Osobowa (1435 mm) z OpenStreetMap: `tools/osm_station.py` → `assets/stations/czestochowa_osobowa.stn`
  (541 odcinków, 97 zwrotnic z numerami, ~29,5 km toru, 0 błędów walidacji), `--station czestochowa`.
  Dane © OpenStreetMap contributors, ODbL. Braki OSM: część zwrotnic bez numeru/geometrii (np. 14–19, 29, 32, 56, 57).
- ✅ Perony z OSM (`railway=platform`) jako linie `p` w `.stn`: oś + szerokość, przycięte do 1,75 m od osi toru,
  w grze szare bryły 0,96 m (placeholder; nie zapisują się jeszcze do mapy `.785t`).

- ⬜ Zaznaczanie wielu elementów, kopiuj/wklej, przesuwanie/obrót całych fragmentów.
- Splajn z parametryzacją po długości, profil pionowy, przechyłka, rozstaw (785 mm).
- Graf torów, zwrotnice (stan zmieniany komendą), `advance(pos, ds)`.
- Generowanie geometrii: szyny jako siatka wzdłuż splajnu, podkłady instancjonowane.
- **Tryb edytora w grze (v1)**: kładzenie i edycja torów, wstawianie zwrotnic,
  undo/redo przez komendy edytora.
- Zapis i odczyt (pierwsza wersja binarnego formatu kafla, tylko sekcja torów).
- Testy jednostkowe geometrii i przechodzenia przez zwrotnice.
**Gotowe, gdy:** da się w grze ułożyć pętlę z mijanką, zapisać, wczytać, a po torach
jeździ debugowy „punkt”.

## M3: Dynamika pociągów, podstawy ✅ (2026-12-09)
- ✅ Moduł `dyn`: skład jako łańcuch 1D, sprzęgi z luzem, zderzaki ze skokiem, tłumienie;
  całkowanie liniowo-niejawne (stabilne przy 60 Hz bez podkroków, O(n)). 20×31 pojazdów: 0,24 ms/tick (Release).
- ✅ Siły: trakcja (stopnie nastawnika, moc, limit przyczepności), hamulec z opóźnieniem wzdłuż składu,
  opory toczenia/powietrza/łuku (Röckl), pochylenie; hamulce trzymają skład na spadku.
- ✅ Gra: lokomotywa testowa + 4 wagony (785 lub 1435 wg toru), nastawnik/hamulec/nawrotnik
  komendami, telemetria w panelu. Zwrotnice zajęte przez cały skład, rozprucie przez każdy pojazd.
- ✅ Hamulec zespolony jako pneumatyka (`dyn/air_brake`): ZG + sprężarka, ZW, PG (komórka na pojazd,
  rozwiązywana niejawnie), ZP, ZS, CH, kran pomocniczy. Sprzęt wybierany per pojazd: kran Oerlikon FV4a
  (przekaźnik, stopnie hamowania) lub Westinghouse W (niesamoodcinający), zawór ESt (stopniowe luzowanie,
  przyspieszacz) lub trójdrożny Westinghouse (luzowanie bezpośrednie, wyczerpywalny), albo brak.
  **Do potwierdzenia:** wyposażenie testowych pojazdów 785 (W + trójdrożne) i parametry (objętości, czasy G/P).
- ✅ Lokomotywy (nadal klocki): **Lxd2** (dane z DSU-L45H: 32 t, 270,5 kW na obwodzie kół, 102,9 kN, 30 km/h,
  czopy 5,5 m, sprężarka 90 m³/h) i **SM42** (6D: 70 t, a8C22 588 kW, 228 kN, 90 km/h, Oerlikon).
  Założenia oznaczone `ASSUMPTION` w `vehicle_def.cpp` (typ kranu Lxd2, liczba pozycji nastawnika, ZG).
- ✅ Numery zwrotnic w torze (format toru v2, v1 nadal czytany), stacja ponumerowana wg schematu,
  napisy: seria na bokach lokomotyw, numery nad rozjazdami (żółte = na zwrotny).
- ✅ Wiele składów (`TrainSystem`): najechanie = styk zderzaków, oba składy łączą się w jeden łańcuch
  z niesprzęgniętym ogniwem (ten sam solver, brak osobnej „kolizji”); sprzęganie przy styku,
  rozprzęganie → składy rozjeżdżają się. Kabina = konkretna lokomotywa (`Driver`), zmiana kabiny
  na postoju, lok może stać odwrotnie (`reversed`). Przewód hamulcowy łączony razem ze sprzęgiem.
- ✅ Dane pojazdów w plikach `assets/vehicles/*.veh` (tekst `klucz = wartość`, jednostki w nazwach,
  literówka = błąd); wbudowane definicje jako zapas, `--export-vehicles` je zapisuje.
- ✅ Węże hamulcowe osobno od sprzęgu, kurki końcowe (otwarty bez węża = upust PG → nagłe),
  rozprzęgnięcie z połączonymi wężami = zerwanie. Hamulec ręczny (nakręcanie ~8 s), odstaw
  stoi na ręcznym. Siły ręcznego = `ASSUMPTION`.
- ✅ Kran: kolejność Odcięcie, Napełnianie (FV4a do ~6 bar w PG), Jazda, Hamowanie 1–5, Nagłe.
  Odluźniacz lokomotywy (ESt: upust ZS do PG; trójdrożny: upust ZP do PG).
- ✅ Bindy numpad: 9/3 kran, 6 jazda, 7/1 pomocniczy, 4 odluźniacz, +/- nastawnik.
- ✅ Minimapa (M): tory (785 brązowe, 1435 szare), zwrotnice (żółte = zwrotny) z numerami,
  wszystkie składy, kamera; zoom +/-; środek na prowadzonej lokomotywie.
- ✅ WLs150 (Lyd2) jako pojazd: 18 t, układ C w sztywnej ramie, 40,7 kN, tylko hamulec pomocniczy
  (bez kranu zespolonego, więc jej wagony mają tylko ręczne). Skrzynia biegów dopiero w M6: na razie
  5 pozycji nastawnika. Wybór w panelu („lok 785”) albo `--loco wls150`. Niepewne wartości = `ASSUMPTION`.
- ✅ Poślizg kół: siła ponad przyczepność szyny → koła buksują, ciągnie tylko 0,7 przyczepności, aż
  maszynista zmniejszy nastawnik. Hamowanie ponad przyczepność → poślizg zablokowanych kół (dłuższa droga).
  Stan szyny dla wszystkich (sucha 1,0 / mokra 0,6 / liście 0,3), piasecznica (X lub Num0, trzymać: +25 %,
  najwyżej do suchej) na lokach z piasecznicą (`sander` w `.veh`).
- ✅ Wózki vs sztywna rama w rysowaniu: wózki skręcają z torem (rama + osie), sztywna rama trzyma osie
  w linii pudła (`axles`, `rigid_frame` w `.veh`). Prowadzenie fizyczne nadal po osi pudła.
- Definicja pojazdu (plik danych): masa, długość, wózki/osie, zderzaki, sprzęg, model 3D.
- Prowadzenie po torze dwóch typów: **wózki** oraz **sztywna rama z osiami**
  (WLs150 ma układ C, bez wózków) → pozycja i orientacja pudła.
- Siły: uproszczona trakcja, uproszczony hamulec, opory ruchu, pochylenie, łuk, przyczepność.
- Skład: sprzęgi i zderzaki sprężysto-tłumiące (test stabilności integratora).
- Kolizje między składami, pchanie, dobijanie, sprzęganie i rozprzęganie (komendami).
- Komendy: nastawnik, hamulec, kierunek, sprzęgnij/rozprzęgnij, zwrotnica.
**Gotowe, gdy:** WLs150 (na razie bryła i uproszczony model) wozi kilka wagonów,
pcha inny skład, a 20 pociągów po 30 wagonów mieści się w budżecie ticku.

## M4–M5.6 (2026-12-09), skrót
- M4: SM42 i Eaos (`.veh`), profil i przechyłka, edytor torów (narzędzia 1–9, widok 2D F2, wymiary, ukresy), perony, mody `assets/mods/`.
- M4.5: launcher (stacja, składy, stawianie na torach, `.scn`, konfiguracje, przyciski Edytor/Generator).
- M5: generator stacji z OSM (Python i C++ `te::osm`), sceneria (domy, płoty, rekwizyty, strefy drzew), Będzin, Dąbrowa, Wrocław, Majdan, Łowicz.
- M5.6 kroki 1–3: `785editor.exe`, okno „New station from OSM”, regeneracja przez `.stn.gen`.
- Pojazdy `.785m`: import E3D w C++ (launcher, `--import-e3d`), SM42 z MaSzyny, reflektory L, pulpit F3, malowania.
- 2026-12-09: assety w `assets/pack/<paczka>/<typ>/` (`game/src/asset_packs.hpp`); usunięte kępy trawy, krzaki psx, sieć trakcyjna, lampy; krzaki z paczki ×20 na otwartym terenie, drzewa ×10 (chunki 256 m).
- 2026-12-09: E3D bez dalekich LOD i cienia (koniec z-fightingu); wnętrze `lowpolyinterior` i kabina `cab1model` w `.785m` v2 (grupy części); światła maską per lampa (F3); malowanie per pojazd w launcherze (`v sm42@6d-099`); pulpity F2/F3 kompaktowe.
- 2026-12-09: dźwięk lokomotywy (miniaudio 0.11.26 + stb_vorbis, moduł `te::audio`): import pisze `model/sounds.txt` z `.mmd`, `LocoSound` miksuje silnik wg obrotów, turbo, silniki trakcyjne, szum jazdy, piszczenie hamulca, syrena (H / F3), `--mute`.
- 2026-12-09: kabina: ruchome części z `.mmd` (nastawnik, kran, nawrotnik, przełączniki świateł, wskazówki, hasler), `.785m` v3; bez postaci (`posers/`); lampy przypisane po geometrii (lewa, prawa, górna); kamera w kabinie (C: pociąg → kabina → swobodna, `--camera cab`).
- 2026-12-09: kamera w kabinie z `driver1sitpos`; czerwone lampy świecą na czerwono; światła gasną bez baterii; podświetlenie przyrządów i kontrolki `i-*` z `.mmd` (F3: PODSW, KABINA); wahanie obrotów (dźwięk, obrotomierz).
- 2026-12-09: suwak FOV w F1; SM42: pozycje -1..-5 nastawnika = hamulec dodatkowy (`brake_notches` w `.veh`, tylko SM42), 11 pozycji jazdy.
- 2026-12-09: SM42 rozruch: wzbudzenie prądnicy z opóźnieniem (5 s), moc silnika ~ obroty², ograniczenie mocą od 7 km/h (`diesel.excitation_*`, `power_exponent`, `hyperbola_speed_ms`); lekka SM42 po 3 s na pełnej: 8 km/h zamiast 18. Pompy tylko z baterią.
- 2026-12-09: zasada: na koniec każdego zadania przegląd wszystkich list (NOW, T0–T10, Tbd, TbdAudio, CD) w CLAUDE.md, skillach `tengine`, `handoff`, `commit`.
- 2026-12-09: drzewa i krzaki: impostory od 200 m (wypalane na CPU z atlasu, 2 na rodzaj, decyzja per komórka 128 m), Będzin 2300 draw calli zamiast 10 700; FXAA w tonemapie (F1).
- 2026-12-09: E3D: koła kręcą się wg przejechanej drogi (`animwheelprefix`), części z zakresem odległości jak w MaSzynie (LOD zamiast pomijania, `.785m` v5); kabina: kółko myszy na nastawniku/kranie/nawrotniku, klik przełączników, przytrzymanie START/STOP/czuwaka/syreny/odluźniacza (przyciski się wciskają).
- 2026-12-09: SM42 6d przerobiony na PS1/PS2 (poza repo: `C:\Users\hamax\Desktop\QC\sm42_6d_ps2`): mniej trójkątów (nadwozie 22,5k→14,7k, kabina 41k→21k), tekstury 256/128 px z paletą 256 kolorów, bez normalmap; narzędzie w `_narzedzie/`.
- 2026-12-09: kompresor `tools/ps2_vehicle/ps2_vehicle.py` (E3D MaSzyny → PS1/PS2: decymacja QEM z zachowaniem UV, tekstury 128/256 px z paletą, skórki 512 px w pełnym kolorze, bez normalmap); SM42 6d: nadwozie 22,5k→10,9k, kabina 41k→15k trójkątów.
- 2026-12-09: Kabina: kontrolki i wskazówki przesuwają się płynnie (`App::animateCabControls`); Hasler odświeża się co 0,25 s, cyka (`tick`, `tacho` w `sounds.txt`).
- 2026-12-09: Czerwone lampy końcowe świecą na czerwono (shader nie rozjaśnia już do bieli); słońce lekko pomarańczowe.
- 2026-12-09: Dźwięki otoczenia (`game/src/ambient_sound.cpp`, `pack/*/ambient/ambient.txt`): las vs otwarta przestrzeń wg drzew w 60 m, ciszej w kabinie.
- 2026-12-09: launcher, „Importuj E3D” → „Nowy model”: opcja „Styl PS1/PS2” (kompresja lekka/średnia/mocna, malowanie 256/512/1024 px, tekstury 64/128/256 px) uruchamia w tle `tools/ps2_vehicle` (Python) i importuje wynik.
- 2026-12-09: import pojazdu automatyczny (launcher: wskaż `.mmd`/`.fiz`/`.e3d`, wszystkie malowania, `.veh` z `.fiz` przez `te::dyn::vehicleDefFromFiz`; ręczny tryb osobno); malowania z `.mat` obok modelu (wagony), nazwy tekstur z `/` na początku.
- 2026-12-09: niebo Soft Skies (CC0, `assets/pack/soft_skies`, wybór „Sky” i „Sky turn” w panelu Render, `--sky`, `--sky-turn`), mgła i słońce z nieba, promienie słońca (`Sun rays`), cieplejsze światło, domyślne ustawienia Look właściciela, mniej moire na torach (podkłady 3D do 72 m, anizotropia 16×).
- 2026-12-10: kompresor PS1/PS2 ok. 10x szybszy (QEM na zwykłych floatach, normalne wektorowo, pula procesów): SM42 ~110 s → 10 s.
- 2026-12-10: import całego folderu MaSzyny jako jeden pojazd: każdy `.mmd` = wariant (`model/<wariant>.785m`, identyczne e3d wspólne), malowania z `textures.txt`, `include` z parametrami `(pN)`, BOM, wymienne tekstury 2–4 (`<malowanie>,N.mat`); PS1/PS2 dla folderu; naprawiony nieaktywny przycisk „Importuj”.
- 2026-12-10: Lokomotywownia (launcher, `--depot [pojazd@malowanie]`): prosty tor, lista pojazdów i malowań, tylko światła/bateria, kamera C: pojazd ↔ kabina.
- 2026-12-10: „Show debug objects” (F1): osie XYZ, przebieg rozjazdów, kozły, napis serii na pudle; domyślnie ukryte.
- 2026-12-10: Lokomotywownia: usuwanie pojazdów i malowań (z potwierdzeniem), wagony bez crasha; `--scenario <plik.scn>`.
- 2026-12-10: koniec toru zatrzymuje skład czołem skrajnego pojazdu, reszta nie najeżdża na zatrzymany (wcześniej wagon wyjeżdżał za tor, a loko w niego wjeżdżało).
- 2026-12-10: Retro Nature Pack: nowe krzaki (zamiast `tree_pack`) i kępki trawy (rodzaj 3) rozsiane po terenie stacji, generowane tylko w 70 m wokół kamery (`GrassField`, `tools/retro_nature.py`).
- 2026-12-10: trawa = płaty `grass_patch` (rozjaśnione) co 2,2 m, 200 m wokół kamery, renderer zostawia tylko widoczne; drzewa/trawa tylko na wielokącie terenu stacji, bez pasa lasu 40 m.
- 2026-12-10: usunięte wiaty peronowe (generatory Python/C++ i `.stn`); podkłady 3D na całym zasięgu.
- 2026-12-10: ambient bez szumu wody (`calm_nature_sounds` wyrzucony z `untamed_nature/ambient/ambient.txt`), ptaki zostają.
- 2026-12-10: dźwięki z `.mmd`: syk FV4a (`airsound*`: hamowanie, napełnianie, nagłe), luzowanie (`unbrake`), `emergencybrake`, piasecznica, odluźniacz, pisk przy ostrym hamowaniu (`brake:`), sprężarka/pompa paliwa (gdy są w `.mmd`), sprzęg i węże, przełączniki kabiny (`soundinc`/`sounddec`/`soundN`); syrena z `soundset` (ST44, 303D) i `horn1` przed `horn2`; pompa oleju ciszej, rozkręca się 0,5 s.
- 2026-12-10: `785.exe --import-sounds <plik.mmd> <pojazd>/model` przelicza same dźwięki; nazwy z nawiasami (`[1007]fv4a_luz`, `07]hiss`) i bez rozszerzenia (`soundbegin: 20786_et22_...`) działają.
- 2026-12-10: syrena dwutonowa (H niski `horn1`, J wysoki `horn2`, F3: SYRENA N/W); ciszej przełączniki, nastawnik, syk; master 0,45; silnik stłumiony w kabinie; pętle narastają/gasną płynnie w 0,5 s; odluźniacz działa w 1–2 s.
- 2026-12-10: syrena: lewy/prawy klik w kabinie = niski/wysoki ton, przyciski F3 (syrena, odluźniacz, piasek) działają; w kabinie dźwięki z zewnątrz przez filtr dolnoprzepustowy (niskie ~30%, wysokie ~15–20%); widok z kabiny skręca z lokomotywą.
- 2026-12-10: T0: wózki `bogie1/2` skręcają w łukach, sprzęgi `coupler<N>_on/off` wg sprzęgnięcia, dym z `smokesource` (kłęby z ditheringiem PS1, gęstszy pod obciążeniem), stożki reflektorów oświetlają świat (do 4, słabe w dzień), podświetlenie najechanej kontrolki w kabinie, przyciski `battery_sw` i `sand_bt`; dźwignia syreny wychyla się w obie strony.
- 2026-12-10: dym gęstszy; zimny silnik / rozruch (pierwsze ~10 s) kopci czarno, gęsto i ciężko (opada); suwaki F1 „Dym”. Launcher: konflikt ID ImGui w „Postawione składy”.
- 2026-12-10: dym opływa pojazdy (wypychany z pudła, ciągnięty wzdłuż przez ruch), domyślnie 2× gęstszy i większy.
- 2026-12-10: dym: zimny silnik = gęste, ciemne kłęby opadające i rozlewające się na boki, ciepły = lekkie jasne dymki; więcej/większy/gęstszy z obrotami; dryf na boki, dym opływa pojazdy zamiast stawać.
- 2026-12-10: hamulce importowanych pojazdów: `MaxBP` w barach (było ×10 → cylinder 44 bar, siła ~10%), siła z układu `BCN/BCR/BCM/BRE` × tarcie 0,15, `KE` = rozrząd stopniowy; `785.exe --fix-brakes <fiz> <veh>` (poprawione 303d, 430wa_w2, bdhpumn, sm31, sp45).
- 2026-12-10: T1: Esc w grze wraca do launchera (wycisza dźwięki, czyści dym); suwaki Look i Dym zapisywane w `assets/mods/settings.txt`; szyny, podsypka i ława torowa scalane w siatki per kafel 256 m (mniej wywołań rysowania).
- 2026-12-10: LOD: tor dalej niż 500 m = jeden płaski pas jednego koloru na kafel (bez szyn i podkładów); budynki dalej niż 600 m = ściany i dachy w jednej siatce w kolorach palety (bez tekstur fasad, 1 wywołanie na kawałek 256 m).
- 2026-12-10: optymalizacja: zestawy instancji rysowane jednym `glMultiDrawElementsIndirect` (Wrocław 493 → 260 wywołań; `gl_BaseInstanceARB` w `mesh.vert`); drogi dalej niż 600 m bez tekstury; lasy dalej niż 1,5 km jako bryły koron 32 m („dywan”); trawa liczona w osobnym wątku; dym sprawdza zderzenia tylko z pobliskimi pojazdami.
- 2026-12-10: pojazdy zresetowane: tylko SM42 (`sm42`, 9 wariantów, 44 malowania) i węglarka 430W (`430wa`), zaimportowane od nowa; reszta w `assets/mods/_backup_vehicles_2026-12-10`. Hamulec z `BCMlo` (pusty wagon) gdy brak `BCM`.
- 2026-12-10: pomiar klatki w grze (F1 „Pomiar”, log `perf` przy zrzucie/wyjściu): Wrocław na RTX 2060 ~1,7–2 ms CPU/klatkę (UI ImGui ~1 ms, renderer ~0,3 ms, dym ~0,07 ms); „16 ms” to tylko pierwsze klatki po wczytaniu.
- 2026-12-10: FPS w tytule okna (bez ImGui, co 0,5 s); F10 = tryb bez interfejsu (żadnych okien ImGui) do sprawdzania maksymalnych FPS (z V = vsync off).
- 2026-12-10: limit FPS (suwak F1, domyślnie 240, 0 = brak, zapis w `settings.txt`), działa bez vsync.
- 2026-12-10: LOD pojazdów: > 300 m bez wnętrza i części < 0,5 m (lampy zostają), > 1 km jedna bryła (oprócz prowadzonego).
- 2026-12-10: edytor: undo/redo obejmuje perony, obiekty, strefy roślinności i płoty (jedna migawka stanu).
- 2026-12-10: edytor: miarka `\` (długości, suma, kierunek, kąt między odcinkami; przyciąga do końców toru).
- 2026-12-10: edytor: obrót węzła w narzędziu 9 (podniesiony węzeł: `,` `.` po 1°, z Shift 0,1°, pole stopni, Enter = obrót w miejscu).
- 2026-12-10: edytor: narzędzie `'` przesuwa, obraca i usuwa budynki, drogi i pojedyncze drzewa z mapy (komendy, undo, zapis stacji).
- 2026-12-10: edytor: połączenie torów (crossover) na łuku: drugi rozjazd szukany po łuku, środek dopasowany (`planConnection`).
- 2026-12-10: edytor: narzędzie `;` złącza: wybór 1–2 wolnych końców, nazwa kierunku, dodaj/usuń, etykiety „-> kierunek” w świecie.
- 2026-12-10: regeneracja stacji: tor scalany per odcinek (usunięte ręcznie nie wracają, dorysowane zostają, zwrotnice/kozły/złącza odtwarzane); fallback: tor w całości.
- 2026-12-10: T3 malowanie podłoża: pędzel `/` (piasek, trawa, kamień, asfalt, gumka; promień `,` `.`), komórki 1 m w `.stn` (`gp`), undo; trawa i drzewa nie rosną na piasku/kamieniu/asfalcie.
- 2026-12-10: T3: generator daje startowe malowanie (parking → asfalt, piasek/plaża → piasek, budowa/nieużytki/kamieniołom → kamień); asfaltowe pomosty przejazdów drogi przez tor; `--camera at:x,y,z,yaw,pitch`.
- 2026-12-10: T3.5 krok 1, 2, 6: motyw UI (grafit + żółty akcent, Segoe UI z ogonkami, `assets/fonts/ui.ttf` ma pierwszeństwo), okna debug w osobnym stylu; menu główne z krążącą kamerą nad stacją; menu pauzy pod Esc; okno Ustawienia (VSync, limit FPS, PS1, FXAA, głośność).
- 2026-12-11: UI: menu główne jako żółty plakat odjazdów (Bahnschrift, granat/żółć), animowane wiersze (pasek wjeżdża, litery zmieniają kolor), ustawienia z zakładkami Obraz/Wygląd/Dym/Dźwięk (zaawansowane z F1), bez podpowiedzi typu „F1 debug”.
- 2026-12-11: UI: ekran ładowania (nazwa stacji na tablicy stacyjnej), pasek jazdy na dole (prędkość, kierunek, nastawnik, PG/CH, kran, czuwak).
- 2026-12-11: UI: komunikaty w prawym górnym rogu (wsuwają się, znikają po 4 s; błędy edycji na czerwono, zapis stacji po polsku).
- 2026-12-14: stacja Zawiercie z OSM (`assets/mods/stations/zawiercie.stn`, 403 odcinki, 36 zwrotnic); nagrywanie zwiastunów: `--record`, `--record-delay`, `--camera-path`, `--drive`, `--window`; zwiastun TikTok w Zawierciu.
- 2026-12-15: release v0.1.0-alpha (zip na GitHubie, bez modeli pojazdów, bryły zamiast nich); modele SM42/430Wa wyjęte z repo; zostały tylko gałęzie main i dev.
- 2026-12-15: T3.5 zrobione: ekran „Nowa jazda” (składanie składu, klik na mapie stacji), osobne głośności i lista klawiszy, pasek narzędzi edytora, mapa w stylu gry; polskie nazwy stacji.
- 2026-12-15: przejazdy: jedna płyta wzdłuż drogi przez wszystkie tory (zamiast klocka na każdym torze), podjazdy tylko na końcach.
- 2026-12-15: T4: generator w stylu gry na pełnym ekranie, prawdziwa mapa w tle (OSM / satelita Esri, libcurl, pamięć na dysku), mapa także bez wczytanych danych (zapytanie Overpass dla widoku), kozły i numery torów z OSM na mapie.
- 2026-12-15: T5: świat z kafli (`te/world/world_file.hpp`, `.wld`, `tile ... auto`, łączenie złączy, przejście 2→1 tor przez rozjazd), sceneria kafli w promieniu 2,5 km, kreator świata (`--world-creator`), światy w „Nowej jeździe”, zapis/wczytanie gry (składy, zwrotnice; `assets/mods/saves/`).
- 2026-12-15: generator sam pobiera dane OSM (Overpass z zapasowymi serwerami), wyjazdy jako punkty z nazwami na mapie, bez przycisków zapytań, „Generuj” zawsze dostępny.
- 2026-12-15: menu główne „Narzędzia” (edytor, generator, kreator światów, import pojazdu E3D w stylu gry); release v0.2.0-alpha z narzędziami (`tools/`, Python, texcook, stationgen).
- 2026-12-16: światy: nazwa pliku `.wld` tylko ASCII (było zepsute „Ś”), końce złączy bliżej niż 1 m łączone wprost (błąd „link: too short”), dokładniejszy zapis położenia kafli; „Nowa jazda” odświeża listę stacji i światów bez restartu gry.
- 2026-12-16: wczytywanie po kawałkach 1024 m: mapa ładuje się w tle za ekranem ładowania (świat testowy 3 s zamiast kilkunastu s i minut przy zmianie kamery), sceneria, tory i drzewa stref liczone na wątkach i wysyłane na GPU porcjami; szybki parser `.stn`, perony z siatką wyszukiwania.
- 2026-12-16: dalekie atrapy do 8 km (ziemia, drogi, budynki, bryły lasu, pas toru) zamiast końca świata; trawa przerzedza się przy końcu zasięgu.
- 2026-12-16: generator bierze perony zapisane w OSM jako relacje (multipolygon); Zawiercie ma peron wyspowy 1/2.
- 2026-12-16: złącza w świecie: końce torów bliżej niż 1 m dociągane łagodnym przesunięciem ostatniego odcinka (Testowy Świat: 0 szczelin).
2026-12-16 restrukturyzacja: mds/ (Docs, Work, Plan, Marketing), role DEV/PLAN/AD, flagi, roadmapa S0-S11, v1.0.0, strona help.
2026-12-16 BUG scenariusz bez składu: guardy hasVehicle w handleInput i panelu debug, kamera swobodna nad torem (app.cpp); test: .scn tylko ze station uruchamia się bez crasha.
2026-12-16 S1.1 granice sąsiednich stacji: loadNeighbors/snapToNeighbors w generator_panel (obrysy z nazwą, przyciąganie 12 px do wierzchołka, potem krawędzi); build OK, do sprawdzenia ręcznie (Ząbkowice -> Zagłębie).
2026-12-16 ps: pełny ekran (F11, Ustawienia, zapis w settings); edytor, generator i kreator światów w głównym oknie gry (enterEditorMode, przycisk Wróć do menu); import w wątku z paskiem postępu; paski ładowania w generatorze (pobieranie, generowanie, kafle mapy); import: równoległa konwersja malowań, pomijanie powtórnej konwersji tekstur; blokada niekompatybilnych (EZT, elektrowozy, 6Dg) w każdej zakładce importu i w importFolder.
2026-12-16 bugi: F11 w menu (obsługa w pętli głównej), okna wyboru pliku/folderu z właścicielem (nie chowają się za fullscreenem), blokada importu czyta EngineType też z .inc (e6act przechodził); log błędu pobierania OSM. Otwarte: generowanie z OSM (Bugs.md).
2026-12-16 work.md 1: panel generatora: komunikat w osobnym polu nad przyciskiem (nie jest zasłaniany), błąd pobierania OSM zawiera błąd każdego serwera. Przyczyny pobierania nie odtworzyłem (bez sieci/GUI), bug zostaje w Bugs.md.
2026-12-16 work.md 2 (S3.0): Nowa jazda: wybór malowania per pojazd, tryb "Bez gracza" (skład stoi na hamulcu postojowym, swobodna kamera), flaga `noplayer` w .scn; w zaawansowanym launcherze checkbox "Bez gracza". Test: .scn z noplayer uruchamia grę bez crasha, lokomotywa stoi na torze.
2026-12-16 work.md 3 (S1.1 ręcznie): NIE sprawdzone w grze (wymaga GUI generatora i plików Ząbkowice/Zagłębie, których nie ma w assets/osm); build OK.
2026-12-16 work.md 4: silniki `.785.eng` (engine/dyn/engine_def.*, assets/mods/engines/): format tekstowy `key = value` (name, maker, sounds, diesel.*), błędy z numerem linii; wybór silnika per pojazd w Nowej jeździe, zapis `v sm42%nazwa+silnika` w .scn; import z MaSzyny bez silnika (diesel.engineless, pojazd nie rusza, komunikat w kabinie i raporcie); silniki: a8C22 - SM42 (pełny), 14D40 - ST44 i 2112SSF - SU45 (tylko max_rpm ASSUMPTION, luki opisane). Nie zrobione: paczki dźwięków silników z .mmd (pole `sounds` jest tylko odwołaniem), ostrzeżenie o niezgodności z przekładnią, wybór silnika w zaawansowanym launcherze, testy jednostkowe parsera.
2026-12-16 work.md C: usunięty pojazd nie znika z Nowej jazdy: DemoSim::setVehicles czyści stare wpisy (przyczyna: merge bez czyszczenia), last.scn przy starcie launchera odfiltrowany z nieistniejących pojazdów, malowań i silników; Nowa jazda przy Jedź pomija usunięte malowanie/silnik. Nie sprawdzone ręcznie w GUI.
2026-12-16 work.md D (S3.5, wersja podstawowa): Nowa jazda: skład jako lista pojazdów (jeden wiersz = jeden pojazd z numerem, malowaniem, silnikiem, znakiem ostrzeżenia), klik otwiera panel z zakładkami Wygląd/Napęd/Hamulec/Ładunek (Wygląd: malowanie + "zastosuj do wszystkich takich", Napęd: silnik + ostrzeżenie, Hamulec i Ładunek: miejsce na B/S3.1), kroki 2 Skład i 3 Start, malowanie/silnik per pojazd (nie per typ). Nie zrobione: zwijane panele, pełny podział na 3 kroki z osobnymi ekranami, test 1280x720.
2026-12-16 work.md A: paczki dźwięków silników (LocoSound::load z folderem paczki zastępuje engine/engine_stop/turbo; paczki z MaSzyny lokalnie w assets/mods/engines/<nazwa silnika>/, poza gitem: a8C22 - SM42 z sm42_v1/6d.mmd, 14D40 - ST44 z st44_v1/st44.mmd; SU45: w MaSzynie nie ma su45 (st45_v2 to ST45), paczki brak), ostrzeżenie o niezgodności obrotów (engineWarning), wybór silnika w zaawansowanym launcherze, komunikat "Brak silnika" w kabinie i toast przy starcie, testy engine_tests.cpp (te_tests Debug: 99/99 OK).
2026-12-16 work.md B pkt 3 (pneumatyka): parametry zużycia klocków i szczelności (klocki, cylindry, PG, ZG, ZP) oraz pojemności ZG (200-2000 l) i ZP (20-300 l) w AirBrakeDef i .veh; wpływ na symulację (zużycie zmniejsza siłę hamowania do 50 %, nieszczelność = strata (1 - szczelność) ciśnienia na sekundę, PG przez upust); zapis w .scn (`^air...`), suwaki w zakładce Hamulec Nowej jazdy (dla lokomotyw). Testy: 104/104 (Debug). ASSUMPTION: zakres szczelności 90-100 %, wzór zużycia, zakresy pojemności. Nie sprawdzone ręcznie w GUI. Pkt 1-2 B (komponenty prądnica/skrzynia jako mody .785.gen/.785.gbx) niezaczęte.
2026-12-16 work.md B pkt 1-2: komponenty wymienne: `.785.gen` (prądnica) i `.785.gbx` (skrzynia, na razie tylko name/maker: żaden pojazd nie ma skrzyni, parametrów symulacji brak) obok `.785.eng`, wspólny parser (ComponentKind), katalog assets/mods/engines/, wybór per pojazd w Nowej jeździe (Napęd), zapis w .scn (`&prądnica`, `*skrzynia`). SM42: prądnica `LSPa-740 - SM42` (wzbudzenie, hyperbola, wartości jak w .veh, wynik jazdy bez zmian), `power_exponent` przeniesiony do silnika `a8C22 - SM42`. ST44/SU45: prądnice GP-312, GP-846B1 jako puste (brak danych, ASSUMPTION). Testy 106/106. Dokumentacja: Docs/Documentation/formats/eng.md, scn.md, veh.md. Nie zrobione: wybór prądnicy i skrzyni w zaawansowanym launcherze, ostrzeżenia o niezgodności prądnicy, sprawdzenie w GUI.
2026-12-16 work.md 1: paczka dźwięków `2112SSF - SU45` z `su45_v2/301d.mmd` (8 linii silnika), lokalnie w assets/mods/engines/ (poza gitem).
2026-12-16 work.md 6: dane silników i prądnic wg zlecenia: 14D40 - ST44.eng, 2112SSF - SU45.eng (moc, obroty, masa, układ w `info.*`, reszta kluczy z a8C22 przeskalowana: obroty, paliwo, ciepło, chłodzenie), GP-312 - ST44.gen i GP-846B1 - SU45.gen (`info.*` + wzbudzenie 5 s / 1 s); każdy szacunek z komentarzem `ASSUMPTION szacunek` i wzorem. Nowe klucze `info.*` (dane opisowe bez wpływu na symulację). a8C22 i LSPa-740 bez zmian.
2026-12-16 work.md 3: (a) wybór prądnicy i skrzyni w zaawansowanym launcherze; (b) `generatorWarning` (obroty znamionowe, moc prądnicy vs silnik; ostrzeżenie w Nowej jeździe i launcherze); (c) skrzynia: parametrów symulacji nie dodano, bo żaden pojazd nie ma skrzyni (przekładnia elektryczna), powód w Docs/Documentation/formats/eng.md. Testy 107/107.
2026-12-16 work.md 2 (S3.5 dokończenie): Nowa jazda z trzema krokami (1 Świat, 2 Skład, 3 Start) jako osobne ekrany z paskiem kroków i przyciskiem Dalej/Jedź; sekcje zwijane (Pojazd, Dodaj pojazd). Zrzut kroku 1 sprawdzony; kroki 2 i 3 nie sprawdzone wizualnie ani w 1280x720.
2026-12-16 work.md 4: pneumatyka wagonów: te same suwaki w zakładce Hamulec (klocki, cylinder, PG, ZP 20-200 l ASSUMPTION; bez ZG), zapis `^air` w .scn.
2026-12-16 work.md 5 (S3.4, pierwsza wersja do oceny wyglądu): Edytor komponentów (component_editor.*): menu Narzędzia, biblioteka z zakładkami i wyszukiwarką, Nowy/Duplikuj/Usuń z potwierdzeniem/Zapisz/Zapisz jako, formularz ze schematu pól (grupy zwijane, suwak + pole + jednostka, tooltip, zakres, znaczki szacunek/brak danych, Potwierdź), wykresy ImDrawList, wybór paczki dźwięków, zapis zachowuje komentarze i nieznane klucze, walidacja parserem. Zrzut sprawdzony (14D40 - ST44). Nie zrobione: odsłuch dźwięku, "Testuj w Lokomotywowni", import/eksport paczki, plakietka źródła. Docs/Documentation/tools/component_editor.md. Uruchomienie: `785.exe --component-editor "14D40 - ST44"`.
2026-12-16 poprawka: edytor komponentów miał podwójnie zakodowane polskie znaki (moja edycja w PowerShellu 5.1 zmieniła kodowanie pliku); naprawione, zbudowane.
2026-12-16 edytor komponentów: stanowisko prób (bateria, pompy, rozruch/stop, nastawnik, obciążenie, zegary obr/woda/olej/moc, przebieg w czasie na modelu diesla z gry) oraz "Testuj w Lokomotywowni" (3D + dźwięk, panel nastawnika w Lokomotywowni; `785.exe --depot sm42 --depot-engine "<nazwa>"`). Nie zrobione: odsłuch w samym edytorze, import/eksport paczki.
2026-12-16 SM42 w Lokomotywowni wyglądał jak niebieskie pudło: lokalny model.785m (gitignore) był złym/niepełnym importem (0.9 MB). Reimport z 6d.mmd daje poprawną lokomotywę (2.8 MB); ZIP-y wysłane koledze mają zły model.
2026-12-16 edytor komponentów: model 3D silnika generowany z danych (układ V/rzędowy/bokser, liczba cylindrów, skok, 2/4-suw; tłoki, korbowody, wał; kolory suwów; obrót myszą) + przekrój i lampki zapłonów; stanowisko prób prądnicy (wzbudzenie, obroty, obciążenie, zegary U/I/P, wirnik, przebieg). Sprawdzony zrzut silnika 14D40 (zatrzymany); animacja przy pracy silnika i stanowisko prądnicy nie sprawdzone wizualnie. Dane układu (cylindry, skok, układ) są w info.* i opcjonalne; bez nich model domyślny.
2026-12-16 edytor komponentów: kreator silnika (grupa Konstrukcja: układ rzędowy/V/bokser, cykl 2/4, liczba cylindrów, średnica, skok, stosunek korbowodu, sprężanie, średnie ciśnienie, doładowanie). Liczy pojemność, moc, moment, prędkość tłoka, ostrzeżenia; model 3D zmienia proporcje i ruch tłoków wg tych pól; przyciski ustawienia mocy z konstrukcji i dobrania ciśnienia do mocy. Wartości domyślne gdy pola brak; nowe pola nie wpływają na symulację jazdy (tylko info.*).
2026-12-16 edytor komponentów: moc silnika liczona z konstrukcji (cylindry, średnica, skok, cykl, średnie ciśnienie, obroty): pole mocy usunięte z formularza, info.power_kw wpisuje się samo przy każdej zmianie i zapisie; wykres mocy i moment z tej samej wartości.
2026-12-16 moc silnika z konstrukcji wchodzi do symulacji: wybrany silnik ustawia moc na szynie (moc silnika x 0.80), wybrana prądnica ją ogranicza (mniejsza z dwóch); bez wybranego silnika moc pojazdu bez zmian. Pola chosenEngineKw/chosenGeneratorKw w VehicleDef, updateRailPower, test (108/108). Moce w trzech plikach .eng zsynchronizowane z konstrukcją (1477, 1229, 590 kW). Nie sprawdzone jazdą w grze, tylko test jednostkowy.
2026-12-16 dźwięki generowane z konstrukcji (sound_synth): silnik (zapłony z liczby cylindrów i cyklu 2/4, obroty jałowe/pośrednie/maks., dźwięk gaśnięcia, turbo/Roots wg info.aspiration) i prądnica (świst tętnień 6-pulsowych z obrotów znamionowych i info.poles). Opcja sounds = generated w .eng/.gen, paczka powstaje w engines/_generated/ (git-ignore) i ładuje się jak zwykła; LocoSound ma linię generator. Odsłuch na stanowiskach w edytorze (przełącznik Dźwięk). Sprawdzone widmem plików (częstotliwości zapłonów zgadzają się), nie odsłuchane na żywo; zrzuty wyłączają audio.
2026-12-16 work.md 8: silniki trakcyjne jako komponent .785.tm (ComponentKind::TractionMotor): parser (tylko diesel.continuous_current/motor_*), applyTractionMotor (parametry cieplne, limit mocy na szynie, liczba silników z traction_motors w .veh, SM42 = 4), tractionMotorWarning (napięcie prądnicy vs max silnika, moc), token ~ w .scn, slot Silniki trakcyjne w Nowej jeździe i launcherze, zakładka w edytorze (wykres moment/prąd, stanowisko prób z nagrzewaniem, generowany dźwięk, LocoSound motor z paczki). Dane: LSa-430 SM42 (DSU, jazda bez zmian), ED-107, ED-107A, ED-118A (ST44), LSa-430 SU45 (reszta szacunki). Testy 110/110. Nie sprawdzone: slot w Nowej jeździe/launcherze wizualnie, dźwięk silnika na żywo. Pytania: parametr continuous_current w sm42.veh to 0.55, a DSU daje 272.5/556 = 0.49 (zostawiłem 0.55, żeby jazda się nie zmieniła); wartości ED-107/118A i LSa-430 SU45 poza mocą to szacunki. Docs/Documentation/formats/tm.md.
2026-12-18 work.md: wycofany system komponentów (decyzja właściciela). Tag backup-components-2026-12-18 (HEAD faa024e, wypchnięty) pozwala wrócić. Usunięte: edytor komponentów, parser .785.eng/.gen/.gbx/.tm (engine_def), sound_synth i generowane dźwięki, linie generator/motor w LocoSound i paczki silników, --component-editor/--depot-engine, panel prób w Lokomotywowni, wybór silnika/prądnicy/skrzyni/silników trakcyjnych w Nowej jeździe i launcherze, tokeny %&*~^ w .scn, ostrzeżenia, chosen*Kw, info.*, import bez silnika (engineless), pneumatyka z suwakami (AirBrakeDef, ^air), docs eng/tm/component_editor/missing_engine, testy engine_tests.cpp. Cofnięte do stanu 76383d5: engine/dyn, loco_sound, import_panel, main_menu, launch_options, sm42.veh. Zachowane: bugfixy (usuwanie pojazdu, setVehicles, last.scn bez nieznanych pojazdów i malowań), generator (komunikat OSM w osobnym polu), F11/okna plików/import/S1.1, malowanie per pojazd i Bez gracza (Nowa jazda i launcher, rekord noplayer w .scn, kamera swobodna). Nowa jazda wróciła do okna sprzed przebudowy (bez trzech kroków i panelu zakładek). Pliki lokalne w assets/mods/engines/ zostają na dysku (poza gitem, nic ich nie czyta); wm15.veh miał klucz diesel.engineless, usunięty ręcznie. Testy: Release 93/93, Debug 93/93. Sprawdzone zrzutami: SM42 jedzie (scenariusz z autostartem, 18 km/h), Nowa jazda z malowaniem i Bez gracza, Lokomotywownia. Niesprawdzone: import z MaSzyny w GUI (kod wrócił do stanu sprzed). Pytanie: 430wa.veh usunięty w commicie 8ffd885 (release 1.0.1), zostawiłem bez zmian.
