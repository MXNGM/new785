# Narzędzia 785

W grze: **Menu główne → Narzędzia** (edytor stacji, generator stacji z OSM, kreator światów, import pojazdu E3D).
Poniżej narzędzia z wiersza poleceń. Skrypty Pythona wymagają Pythona 3.10+, część także `numpy` i `Pillow`
(`pip install numpy pillow`). Uruchamiaj je z katalogu gry (tam, gdzie `785.exe`).

| Narzędzie | Do czego |
|---|---|
| `ps2_vehicle/ps2_vehicle.py` | pojazd MaSzyny (.e3d) w stylu PS1: mniej trójkątów, małe tekstury (używa go import pojazdu w grze) |
| `blender/io_import_e3d.py` | dodatek do Blendera: import modeli E3D z MaSzyny |
| `station_gen.py` | stacja z OpenStreetMap (`--polygon <nazwa>.geojson --out assets/mods/stations/<nazwa>.stn`) |
| `station_generator/index.html` | rysowanie obszaru stacji w przeglądarce (zapis .geojson dla `station_gen.py`) |
| `osm_station.py` | starszy generator torów stacji z OSM |
| `make_ballast.py`, `make_grass.py` | tekstury tłucznia i trawy |
| `psx_models.py`, `psx_textures.py` | proste modele i tekstury scenerii w stylu PS1 |
| `prop_pack.py`, `tree_pack.py`, `retro_nature.py` | paczki modeli (rekwizyty, płoty, drzewa, krzaki) do formatu 785 |
| `kenney_pack.py` | paczki Kenneya (CC0, glb z zewnętrzną teksturą) do rekwizytów 785: osadza teksturę, wypieka skalę w wierzchołkach, woła `prop_pack.py` |
| `texcook.exe` | PNG → DDS (`texcook <png> <dds> --format bc1`) |
| `stationgen.exe` | generator stacji z wiersza poleceń (to samo co w edytorze) |

Kod źródłowy `texcook.exe` i `stationgen.exe`: `texcook/`, `stationgen/`.
