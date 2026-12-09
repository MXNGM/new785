# 785 / TEngine: roadmapa

Realistyczny symulator kolei na własnym silniku (C++20, OpenGL, później Vulkan).
**Teraz robimy grę na normalnym torze (1435 mm).** Wąski tor (785 mm) jest zamrożony i wróci
później. Rozstaw zostaje parametrem, więc gra ma docelowo obsłużyć dowolny rozstaw.

To jest przegląd do oglądania. Dokładny opis każdego etapu jest w osobnym pliku w `docs/roadmap/`.

Status: ⬜ nie zaczęty · 🟨 w trakcie · ✅ zrobiony

| Etap | Co | Status | Plik |
|---|---|---|---|
| M0–M3 | Fundament, renderer, tory i edytor, dynamika pociągów | ✅ | `roadmap/DONE.md` |
| M4 | Normalny tor: SM42 naprawdę, węglarki, profil i przechyłka, edytor profesjonalny, perony | ✅ (resztki w `M+.md`) | `roadmap/M4-normalny-tor.md` |
| M4.5 | Launcher (tymczasowy): wybór mapy, składanie składów, stawianie na torach, „Graj” | 🟨 kroki 1–5 ✅, do sprawdzenia w grze | `roadmap/M4.5-launcher.md` |
| M5 | Generator stacji z OSM: tory, perony, trawa, lasy, budynki, drogi, złącza | 🟨 generator i sceneria ✅, do sprawdzenia w grze na Windows | `roadmap/M5-generator-stacji.md` |
| M5.5 | Malowanie podłoża w edytorze: piasek, trawa, kamień, asfalt | ⬜ | `roadmap/M5.5-malowanie-podloza.md` |
| M5.6 | Edytor jako osobny program, z generatorem stacji z OSM w środku | 🔶 | `roadmap/M5.6-edytor-osobno.md` |
| M6 | Świat z kafli: łączenie stacji, menu główne, kreator świata, zapis gry | ⬜ | `roadmap/M6-swiat-z-kafli.md` |
| M6.5 | Generator z prawdziwą mapą: wielokąty rysowane na mapie OSM, granice (złącza) przez klik w koniec toru | ⬜ | `roadmap/M6.5-generator-z-mapa.md` |
| M7 | Gracz i kabina: chodzenie, wsiadanie, prosta kabina SM42 z przełącznikami | ⬜ | `roadmap/M7-gracz-i-kabina.md` |
| M8 | GUI gry: ładne menu, pauza, ustawienia grafiki | ⬜ | `roadmap/M8-gui.md` |
| M9 | SCS-1 testowo: zdalny pulpit po TCP | ⬜ | `roadmap/M9-scs.md` |
| M10 | SRK naprawdę: mechaniczne, suwakowe, przekaźnikowe, komputerowe | ⬜ | `roadmap/M10-srk.md` |
| M+ | Resztki etapów do powrotu (brak danych, materiałów, testu): skrzyżowania, klotoida, podkład, obrotnica, dane SM42 | | `roadmap/M+.md` |
| Później | Dźwięk, multiplayer, mody (pojazdy w M4, modele później), wykolejenia, pogoda i przyczepność, modele 3D, wąski tor, Vulkan | | `roadmap/BACKLOG.md` |

---

## M4: Normalny tor (1435 mm) ✅
- Gra wczytuje tylko 1435. Wąski tor schowany, ale kod nadal rozumie dowolny rozstaw.
- SM42 symulowana według prawdziwych danych (Claude szuka ich w internecie): silnik a8C22,
  prądnica, silniki trakcyjne, chłodzenie, pneumatyka, uruchamianie po kolei.
- Węglarki Eaos.
- Tor z pochyleniami i przechyłką.
- Edytor „profesjonalny”: rozjazdy z katalogu, tory równoległe, numery, wymiary.
- Perony (jednokolorowe klocki) zapisują się w mapie.
- Pojazdy jako mody (`assets/mods/`), obrotnice w edytorze.

## M4.5: Launcher 🟨
- Tymczasowy ekran ImGui w `785.exe`, przed menu z M6.
- Wybór stacji i pojazdów z `assets/mods/` (podfoldery).
- Składanie składu, stawianie składów na torach na mapie z góry, wybór składu gracza.
- Scenariusz w tekstowym `.scn`; ostatnie ustawienie wczytuje się przy następnym starcie.
- `--station` / `--map` omija launcher, `--launcher` go wymusza.

## M5: Generator stacji 🟨
- Na stronie w przeglądarce rysujesz dowolny wielokąt na mapie, a skrypt robi z niego stację.
- Z OSM: tory, zwrotnice, perony, lasy (drzewa wstawiane same), budynki (klocki), drogi (asfalt).
- Trawa z teksturą. Teren na razie płaski.
- Na każdym wyjeździe stawia **złącze** (1 albo 2 tory w stałym rozstawie), żeby stacje dało
  się spinać.
- Drzewa to na razie prosty model bazowy, który podmienisz na swój.
- Test: Będzin i Dąbrowa Górnicza (wspólne złącze pasuje co do centymetra). Do tego Wrocław Główny.

## M5.5: Malowanie podłoża ⬜
- W edytorze malujesz pędzlem materiał podłoża: piasek, trawa, kamień, asfalt.
- Zapisuje się w stacji, generator z OSM daje tylko punkt startu (trawa, asfalt dróg).

## M5.6: Edytor osobno 🔶
- Edytor stacji to osobny program (`785editor.exe`), nie tryb w grze.
- W nim generujesz stację z OSM (mapa, wielokąt, „Generuj”) i od razu ją poprawiasz, potem zapisujesz `.stn`.
- Gra tylko wczytuje gotowe stacje.
- Zrobione: `785editor.exe`, generator w C++ (zgodny z Pythonem na 5 stacjach), okno z mapą i wielokątem,
  regeneracja bez kasowania ręcznych zmian. Zostało: edycja budynków/dróg/drzew i ręczne złącze.

## M6: Świat z kafli ⬜
- Kafel to stacja z kawałkiem szlaku. Stacje spinasz złączami, a pociąg przejeżdża przez złącze
  jak przez portal, bez ładowania.
- Menu główne: Nowa gra, Wczytaj, Kreator świata (składasz kafle i zapisujesz świat), Wyjdź.
- Zapis i wczytanie gry.
- Plik świata posłuży później też serwerom multiplayer.

## M6.5: Generator z prawdziwą mapą ⬜
- W generatorze jest normalna mapa i na niej rysujesz wielokąty: co i jaki zakres wygenerować.
- Granice (złącza) dodajesz klikając koniec toru, a nie wpisując nazwy.

## M7: Gracz i kabina ⬜
- Chodzenie po stacji, podejście do lokomotywy, wsiadanie, chodzenie po kabinie, siadanie.
- Kamery: z oczu, swobodna (jak teraz) i na lokomotywę.
- Prosta kabina SM42 z klocków z klikanymi przełącznikami. Nastawnik, pompa oleju i reszta
  dojdą później.

## M8: GUI gry ⬜
- Proste, ale ładne menu, które zostaje w grze.
- Pauza: Kontynuuj, Ustawienia, Wyjdź z gry.
- Ustawienia: na razie tylko grafika, ale przygotowane na więcej zakładek.

## M9: SCS-1 (test) ⬜
- Pulpit SCS-1 łączy się z grą po TCP, przestawia zwrotnice i semafory, widzi zajętość torów.

## M10: SRK naprawdę ⬜
- Prawdziwe urządzenia: mechaniczne (dźwignie), suwakowe, przekaźnikowe, komputerowe.
- Semafory, przebiegi, zależności, blokada liniowa między stacjami, pulpit dyżurnego.

## Później
Dźwięk, multiplayer, twoje modele lokomotyw i drzew, powrót wąskiego toru (WLs150, Lxd2),
inne rozstawy, Vulkan, wykolejenia i uszkodzenia, pogoda i rozwinięta przyczepność, mody
(paczki modeli, skrypty).

## Kiedyś
Pomysły bez terminu, zrobimy je, kiedy uznasz, że czas:
- Mapa wysokości (górki, doliny, nasypy, przekopy). Do tego czasu teren jest płaski.

---

## Sprzęt
| | Minimum (musi działać) | Typowy |
|---|---|---|
| CPU | Xeon E5-1650 v1 | ten sam |
| GPU | GTX 960, 2 GB | RTX 2070 |
| RAM | proces ≤ 4 GB | 16 GB |

Cel: 60 FPS, grafika lekka i low-poly. **Styl: PSX** (jak gry z PlayStation 1): mało wielokątów,
małe tekstury, proste kolory.

## Inne dokumenty
- `docs/HANDOFF.md`: stan pracy i pułapki.
- `docs/DECISIONS.md`: dziennik decyzji.
- `docs/SCS.md`: notatki o pulpicie SCS-1.
- `docs/vehicles/`: dane pojazdów.
