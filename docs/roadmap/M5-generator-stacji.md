# M5: Generator stacji (OSM) 🟨

**Stan (2026-12-09):** generator, strona, format i rysowanie scenerii zrobione i przetestowane automatycznie
(clang/Linux, bez okna). Wygenerowane: Będzin, Dąbrowa Górnicza (wspólne złącze na lon 19.163 pasuje co do 1 cm),
Wrocław Główny. Zostało: obejrzeć w grze na Windows i zmierzyć FPS na presecie niskim (`M+.md`).

**Cel:** wybierasz dowolny obszar na mapie, a generator robi z niego gotowy kafel-stację:
tory, zwrotnice, perony, trawę, lasy, budynki, drogi i złącza do sąsiednich stacji.
Teren jest płaski (mapa wysokości jest w „Kiedyś” w `BACKLOG.md`, nie robimy jej teraz).

## Jak to działa
1. **Strona HTML** (`tools/station_generator/index.html`): mapa OSM w przeglądarce. Rysujesz
   wielokąt dowolnego kształtu, wpisujesz nazwę stacji i zapisujesz plik GeoJSON.
   Biblioteka mapy i rysowania (np. Leaflet) to nowa zależność narzędzia, więc najpierw pytamy
   właściciela.
2. **Skrypt Python** (`tools/station_gen.py`, rozwinięcie `tools/osm_station.py`): bierze
   wielokąt, pobiera dane OSM przez Overpass (mirror `overpass.private.coffee`) i generuje kafel.
   Odpowiedzi Overpass są cache'owane na dysku, bo właściciel ma słaby internet.
3. **Gra** wczytuje kafel i sama go listuje, jak dziś stacje.

**Decyzja na starcie etapu:** czy generator pisze rozszerzony `.stn` (tekst), czy od razu
`.785t` z nowymi sekcjami. Zapisać w `DECISIONS.md`.

## Co generuje
- **Tory i zwrotnice** z numerami (jak `osm_station.py`), tylko 1435. Inne rozstawy pomija
  z ostrzeżeniem.
- **Perony** z `railway=platform`, przycięte na 1,75 m od osi toru, jako jednokolorowe klocki.
- **Teren:** płaska siatka w obrębie wielokąta z **teksturą trawy**. Teksturę Claude robi sam,
  proceduralnie, i przepuszcza przez `texcook` do DDS.
- **Lasy:** obrysy `landuse=forest` i `natural=wood` wypełnione drzewami. Rozkład losowy ze
  stałym ziarnem, stała gęstość i odstęp od torów i dróg. Pojedyncze drzewa z `natural=tree`.
- **Drzewo bazowe:** prosty model low-poly zrobiony przez Claude (pień i korona, 2–3 warianty
  w kolorach). Właściciel podmieni je potem na swoje modele (`BACKLOG.md`, „Modele 3D”).
- **Budynki:** obrysy `building=*` jako klocki z płaskim dachem, w jednym kolorze. Wysokość
  z `height` albo `building:levels` × ok. 3 m, inaczej domyślna dla domu i dla bloku.
- **Drogi:** `highway=*` jako płaski asfalt o szerokości według klasy drogi, bez krawężników.
  Przejazd kolejowy to asfalt nad torem.
- **Złącza:** tam, gdzie tor przecina granicę wielokąta (opis niżej).

## Złącza (standard)
- Kafel to stacja z kawałkiem szlaku w każdą stronę. Każdy wyjazd kończy się złączem.
- Typy: jednotorowe i dwutorowe. Międzytorze na złączu jest stałe: Claude dobiera je
  z przepisów PKP PLK i zapisuje w `DECISIONS.md`.
- Złącze to prosty odcinek toru o stałej długości plus płaski pas terenu o stałej szerokości,
  bez scenerii. Dzięki temu dowolne dwa złącza tego samego typu zawsze do siebie pasują.
- Generator prostuje tor tuż przy granicy, stawia złącze i nadaje mu nazwę kierunku
  (np. „Dąbrowa Górnicza”).
- Złącze można też postawić ręcznie w edytorze, dla stacji budowanej od zera.
- Samo spinanie kafli w grze jest w M6.

## Budżet
- Las na GTX 960: instancing, culling chunków, LOD (daleko billboard albo nic), limit drzew
  w presecie niskim. Pomiar w Tracy.
- Generowanie jest offline (Python). Gra tylko wczytuje gotowe dane.

## Test
Będzin i Dąbrowa Górnicza: dwa wielokąty, dwa kafle, a złącza na wspólnym szlaku pasują do siebie.

## Gotowe, gdy
Zaznaczasz wielokąt wokół Będzina, jeden przebieg skryptu daje kafel, a gra pokazuje stację
z torami, peronami, trawą, lasami, budynkami, drogami i złączami w 60 FPS na GTX 960
(preset niski).
