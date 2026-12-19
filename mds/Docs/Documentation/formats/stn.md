
## prop (rekwizyty i modele z paczek)
`prop <model> <x> <z> <yaw°> [<wysokość m> <średnica m>]`: model z `pack/<pack>/prop|model/<model>/<model>.glb` stoi na ziemi. Dwie ostatnie liczby są opcjonalne (stare pliki bez nich ładują się tak samo; 0 = rozmiar modelu). Gdy podane i model ma wpis w `pack/<pack>/model/points.txt` (`nazwa ref_wys ref_śr część min max tile_v`), gra rozciąga część `shaft` (wysokość w granicach min..max, `top` przesuwa się, V tekstury `shaft` liczone z `tile_v`) i skaluje całość w XZ do średnicy. Generator wpisuje tu `height` i `diameter` z tagów OSM obiektu (komin, silos, zbiornik, wieża, maszt). Warianty modelu (wysokość zaokrąglona do 1 m, skala XZ co 0,05) są cache'owane.

## Klasy budynków (generator)
`assets/mods/buildings/classes.txt`: `klasa wysokość_domyślna auto|flat tag=wartość,wartość ...` (pierwsza pasująca linia wygrywa; `height`/`building:levels` z OSM mają pierwszeństwo, `flat` wyłącza dach dwuspadowy). Do `.stn` trafia tylko wynik (`bld`/`house`), format budynku bez zmian.
