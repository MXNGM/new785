
## prop (rekwizyty i modele z paczek)
`prop <model> <x> <z> <yaw°> [<wysokość m> <średnica m>]`: model z `pack/<pack>/prop|model/<model>/<model>.glb` stoi na ziemi. Dwie ostatnie liczby są opcjonalne (stare pliki bez nich ładują się tak samo; 0 = rozmiar modelu). Gdy podane i model ma wpis w `pack/<pack>/model/points.txt` (`nazwa ref_wys ref_śr część min max tile_v`), gra rozciąga część `shaft` (wysokość w granicach min..max, `top` przesuwa się, V tekstury `shaft` liczone z `tile_v`) i skaluje całość w XZ do średnicy. Generator wpisuje tu `height` i `diameter` z tagów OSM obiektu (komin, silos, zbiornik, wieża, maszt). Warianty modelu (wysokość zaokrąglona do 1 m, skala XZ co 0,05) są cache'owane.

## Klasy budynków (generator)
`assets/mods/buildings/classes.txt`: `klasa wysokość_domyślna auto|flat tag=wartość,wartość ...` (pierwsza pasująca linia wygrywa; `height`/`building:levels` z OSM mają pierwszeństwo, `flat` wyłącza dach dwuspadowy). Do `.stn` trafia tylko wynik (`bld`/`house`), format budynku bez zmian.

## Malowanie podłoża (`gp <materiał> <z> <x> <liczba>`)
Komórki 1 m (przebieg `liczba` komórek w osi x od `x`, wiersz `z`). Materiały: 1 piasek, 2 trawa, 3 żwir (kamień), 4 asfalt, 5 pole orne, 6 beton (utwardzenie), 7 goła ziemia; 0 = gumka (tylko w edytorze). Wszystko poza trawą wyklucza trawę i drzewa. Starsze pliki (materiały 1..4) ładują się bez zmian. Generator maluje: `landuse=farmland` 5; `industrial`/`retail`/`commercial` 6; `farmyard` 7 (szeroki teren, niżej), potem `amenity=parking` 4, `natural=sand|beach` i `leisure=playground` 1, `construction|brownfield|quarry|bare_rock|scree` 3, `amenity=marketplace` i `place=square` 6 (wyżej, wygrywają z szerokim terenem).

## Kolor ścian budynku (`bld.<klasa>@<hex>`)
Budynek z tagiem `building:colour` (nazwa albo `#rgb`/`#rrggbb`) dostaje po klasie przyrostek `@rrggbb`, np. `bld.tenement@b84a3a 12.00 x z ...`. Hex to najbliższy z 10 odcieni z `Source/engine/core/include/te/core/building_tints.hpp` (biały, kremowy, żółty, pomarańczowy, czerwony, brązowy, szary, zielony, niebieski, różowy). Gra tworzy po jednym materiale elewacji na klasę i odcień (mnożnik koloru tekstury, 70% odcienia). Nieznany odcień albo klasa bez tekstury: ściany jak bez koloru. Stare pliki bez `@` bez zmian. `roof:colour` jeszcze nie jest obsługiwane.

## Rodzaj dachu i rekwizyty na dachach
- Klasa budynku może mieć przyrostek `^<rodzaj dachu>` (po ewentualnym `@<hex>`): `bld.house@e8c860^slate`. Rodzaje to tekstury dachów paczki (`roofs.txt`: `tiles_red`, `tiles_brown`, `slate`, `metal_grey`, `metal_rust`, `flat_tar`, `flat_gravel`, `copper`). Generator wybiera go z `roof:material` (np. `roof_tiles`, `slate`, `metal`) i `roof:colour` (czerwony, brązowy, szary, zielony, biały); bez tagów gra losuje jak dotąd.
- `prop <model> x z yaw [wysokość średnica [podniesienie]]`: czwarte pole opcjonalne to wysokość nad ziemią w metrach (rekwizyt stojący na dachu). Generator stawia na dachach `c_roof_chimney` (dachy dwuspadowe), `c_roof_vent`, `c_roof_ac`, `c_roof_antenna` (dachy płaskie, wysokie budynki), do 1200 sztuk na stację.

## Dziedzińce (otwory w budynkach)
Format nie ma otworów: generator łączy każdy otwór z obrysem zerowej szerokości mostkiem (`bridgeHoles`), więc budynek z dziedzińcem to jeden pierścień, w którym punkty mostka występują dwa razy (przed i po obejściu otworu). Ściany otworu wychodzą na zewnątrz dziedzińca, a dach ma dziurę (triangulacja pomija powtórzone punkty). Gdy żaden mostek nie jest widoczny, budynek jest pomijany.

## Płoty: rodzaje
`fence <rodzaj> x z x z ...`: 0 siatka metalowa, 1 płyty betonowe, 2 mur ceglany, 3 drewno, 4 żywopłot (`barrier=hedge` albo `fence_type=hedge`; model `fences/fence/hedge`, linia `4 hedge 0 2` w `fences.txt`, powstaje z `Tools/make_hedge.py`). Na dachach dwuspadowych generator stawia też lukarny (`c_roof_dormer`, na połaci, frontem na zewnątrz), na płaskich świetliki (`c_roof_skylight`).

## Teren (`hm`, `hr`)
`hm x0 z0 komórka nx nz` opisuje siatkę wysokości (węzeł (0,0) w x0, z0, odstęp `komórka` m, 8 m z generatora), potem `nz` wierszy `hr k h h h ...` po `nx` liczb (centymetry nad poziomem początku stacji, y = 0). Bez tych rekordów ziemia jest płaska. Wysokość w punkcie to interpolacja po trójkątach komórki (przekątna (i,k)-(i+1,k+1)), tak samo jak siatka ziemi w grze (`te/world/terrain.hpp`). Gra kładzie na tej wysokości ziemię, drogi, budynki, drzewa, rekwizyty i płoty; tory zostają płaskie (y = 0), więc generator spłaszcza teren przy torach (pełne wysokości dopiero 100 m od toru, zero w 25 m). Przy ponownym generowaniu z `.gen` teren zawsze bierze się z nowego pliku, bez scalania ręcznych zmian.

## Nastawnie (`sb`) i profil pionowy torów
`sb x z wysokość nazwa` (spacje w nazwie jako `_`): napis nad nastawnią, `wysokość` to wysokość kalenicy nad ziemią [m]. Generator bierze nastawnie z OSM (`railway=signal_box`, obrys budynku), stawia na nich domek (`house`) i zapisuje `railway:ref` (np. `ŁC`, `DG`, `B`) albo nazwę. Napis rysuje gra nad dachem; wyłącza się go w menu deweloperskim ("Signal box labels", domyślnie włączone).
Gdy stacja ma teren (`hm`/`hr`), segmenty `s` mają wysokości z NMT: wysokość torów to wysokość gruntu + 0,45 m (główka szyny). Generator liczy wysokość w węzłach sieci (średnia z 9 punktów NMT w promieniu 10 m, wygładzona po sieci), ogranicza spadek do 25 ‰ na segmencie i interpoluje punkty kontrolne liniowo. Teren przy torach: pełna wysokość toru do 6 m od osi, pełny teren z NMT od 60 m (nasypy i przekopy wynikają z terenu pomiędzy). Wysokości są względem początku stacji (y = 0 w punkcie `origin`), więc sąsiednie stacje świata mają różne poziomy odniesienia (połączenia `.wld` jeszcze tego nie uwzględniają).
