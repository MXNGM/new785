# generator (`Source/game/src/generator_panel.*` + `engine/osm`)
Pełnoekranowy panel w stylu gry: podkład z kafelków (`map_tiles.*`, libcurl, `assets/osm/tiles/`), OSM (bez Esri), źródło danych plik .osm.pbf (`pbf.cpp`) lub Overpass, obrys stacji (wielokąt), wyjazdy jako punkty (nazwa trafia do złącza `.stn`), `startFetch` pobiera Overpass sam (serwery zapasowe, `assets/osm/<nazwa>.json`), podgląd w tle `pollPreview`, Generuj.
Plan S1: granice sąsiadów, chunki 512 m, `.stn2`, budynki z wielokątów.
