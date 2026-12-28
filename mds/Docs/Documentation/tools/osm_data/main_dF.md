# Dane OSM: skąd wziąć i jak użyć

Generator stacji (`785editor`, panel Generator) czyta dane OpenStreetMap z dwóch źródeł. Przełącznik "Dane OSM" w panelu zapamiętuje wybór i ścieżkę pliku w `assets/osm/source.txt`.

## Co to jest PBF
`.osm.pbf` to skompresowany plik binarny z danymi OpenStreetMap: wszystkie drogi, tory, budynki i inne obiekty regionu w jednym pliku (Protocolbuffer Binary Format, bloki skompresowane zlib). Jest o kilka razy mniejszy od XML i czyta się go lokalnie, więc generator nie musi pytać serwera Overpass o każdą stację. Geofabrik codziennie wystawia gotowe ekstrakty państw i województw.

## Plik OSM (zalecane)
1. Pobierz ekstrakt regionu `.osm.pbf` z Geofabrik (download.geofabrik.de, Polska: `europe/poland`, województwa: np. `silesia-latest.osm.pbf`). Pobieranie ręczne, raz na region, rozmiar kilkadziesiąt do kilkuset MB.
2. W generatorze wybierz "Plik OSM", "Wybierz plik .osm.pbf…" i wskaż plik. Plik zostaje tam, gdzie leży (nic nie kopiujemy do repo).
3. Narysuj obszar stacji i kliknij Generuj. Gra czyta plik (3 przebiegi, pasek postępu), zapisuje wycinek do `assets/osm/<nazwa>.json` i generuje stację. Offline, bez limitów.
- Czytnik: `engine/osm/src/pbf.cpp` (bez nowych bibliotek, zlib przez stb). Brany jest wycinek obszaru z marginesem ok. 300 m (ramka ~500 m dla dróg przecinających obszar), stacje `railway=station|halt` w promieniu 15 km, brakujące węzły dróg i członkowie relacji.
- Katalog `Source/assets/osm/pbf/` jest w `.gitignore`.

## Internet (Overpass, potem API OSM)
Działa dla dowolnego miejsca na świecie, bez pliku. Kolejność:
1. **Overpass** (pełne dane z sąsiednimi stacjami): serwery `overpass.private.coffee`, `maps.mail.ru`, `overpass-api.de`; przed żądaniem sprawdzany jest `/api/status`, błędy 5xx i timeouty ponawiane z przerwą 3 s i 9 s, kody 403/406/429 bez ponawiania. Jedno żądanie na stację.
2. **Oficjalne API OSM** (`api.openstreetmap.org/api/0.6/map.json?bbox=…`), gdy Overpass zawiedzie: tylko obszar stacji (bez sąsiednich stacji w promieniu 15 km). Limit 50 000 węzłów: przy kodzie 400 obszar dzielony jest na ćwiartki (do 3 poziomów, przerwa 0,6 s między żądaniami). Elementy z kafelków są scalane bez duplikatów.
3. Gdy oba źródła zawiodą, wyskakuje okno "Brak danych OSM": prosi o plik `.osm.pbf` regionu z Geofabrik (przycisk otwiera stronę, drugi wybiera plik i przełącza na "Plik OSM").
Wynik trafia do `assets/osm/<nazwa>.json`.

## Licencja i podpisy
Dane OSM: © współtwórcy OpenStreetMap, ODbL 1.0 (openstreetmap.org/copyright). Napis jest w menu Narzędzia i w panelu generatora; nagłówek `# Data (c) OpenStreetMap contributors, ODbL 1.0` jest w każdym `.stn`. Pliki stacji wygenerowane z OSM są bazą pochodną: publikowane osobno mają być na ODbL. Kafelki tła z `tile.openstreetmap.org` (lekkie użycie, cache, podpis "© OpenStreetMap"). Zdjęcia satelitarne Esri usunięte (regulamin).

## Wysokości terenu (NMT GUGiK)
Generator pobiera wysokości terenu tylko po zaznaczeniu pola "Pobierz wysokości terenu (NMT GUGiK, ok. 2 MB)" przy przycisku Generuj (domyślnie wyłączone: właściciel oszczędza internet; plik raz pobrany jest w cache i używany dalej bez sieci). Dane to wysokości terenu z otwartych danych GUGiK (numeryczny model terenu, usługa WCS `mapy.geoportal.gov.pl`, GeoTIFF float32 w układzie PL-1992). Pobierany jest tylko prostokąt obszaru stacji z marginesem 100 m (piksel 4 m, najwyżej 1200 px; Będzin 2,3 km x 3,5 km to ok. 2 MB), nigdy kafelki ani regiony. Plik ląduje w `assets/osm/<nazwa>.nmt.tif` z adresem zapytania w `<nazwa>.nmt.txt` (zmiana obszaru = nowe pobranie). Brak odpowiedzi nie przerywa generowania: stacja jest wtedy płaska, a komunikat to mówi. Teren trafia do `.stn` jako `hm`/`hr` (`formats/stn.md`). Dane poza Polską: brak (usługa pokrywa tylko Polskę). Z linii poleceń: `stationgen --polygon x.geojson --nmt-url` drukuje adres, `--nmt plik.tif` używa pobranego pliku. Źródło: GUGiK, dane otwarte (Geoportal).
