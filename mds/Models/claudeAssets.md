# claudeAssets.md: assety zrobione przez AI (do późniejszego usunięcia)

Zasada: każdy asset zrobiony przez AI ma nazwę `c_<nazwa>` i wpis tutaj (wszystkie pliki, żeby dało się je usunąć jednym ruchem). Nowe modele dopisuj na końcu.

## Paczka `ps2_industry` (cały folder do usunięcia: `Source/assets/pack/ps2_industry/`)
Skrypt generujący: `Tools/ps2_industry.py`. Wpis w `Source/assets/pack/SOURCES.md` (wiersz `ps2_industry`).

| Asset | Gra: `Source/assets/pack/ps2_industry/model/<nazwa>/` | Blender: `mds/Models/blend/` | Podgląd: `mds/Models/preview/` |
|:--|:--|:--|:--|
| `c_hall_sawtooth` | `.glb` `.png` `.dds` | `c_hall_sawtooth.blend` | j.w. |
| `c_warehouse` | j.w. | `c_warehouse.blend` | j.w. |
| `c_container20` | j.w. | `c_container20.blend` | j.w. |
| `c_container20_blue` | j.w. | `c_container20_blue.blend` | j.w. |
| `c_container20_grey` | j.w. | `c_container20_grey.blend` | j.w. |

## Paczka `ps2_buildings` (cały folder do usunięcia: `Source/assets/pack/ps2_buildings/`)
Skrypt: `Tools/ps2_buildings.py`, `Tools/ps2_rail.py`. Wpis w `SOURCES.md`. Źródłowe PNG tekstur kafli: `mds/Models/tex_src/c_*.png`.

| Asset | Pliki |
|:--|:--|
| `c_chimney`, `c_silo`, `c_tank` (części `base`/`shaft`/`top`) | `model/<nazwa>/<nazwa>.glb/.png/.dds` + `<nazwa>_shaft.png/.dds`; `mds/Models/blend/<nazwa>.blend`; podglądy `mds/Models/preview/<nazwa>*` |
| `c_roof_chimney`, `c_roof_vent`, `c_roof_dormer`, `c_roof_skylight`, `c_roof_ac`, `c_roof_antenna` | `model/<nazwa>/<nazwa>.glb/.png/.dds`; `.blend` i podglądy j.w. |
| `c_power_tower`, `c_mast`, `c_crane`, `c_street_lamp`, `c_power_pole`, `c_water_tower` (części `base`/`shaft`/`top`), `c_transformer` (bez skalowania) | `model/<nazwa>/<nazwa>.glb/.png/.dds` (+ `<nazwa>_shaft.png/.dds` dla modeli z `shaft`); `.blend` i podglądy j.w. |
| `c_facade_<klasa>` (11 klas: tenement, block, house, office, shop, school, church, industrial, warehouse, garage, barn) | `tiling_texture/c_facade_<klasa>.dds`, źródło `mds/Models/tex_src/c_facade_<klasa>.png` |
| `c_roof_<rodzaj>` (tiles_red, tiles_brown, slate, metal_grey, metal_rust, flat_tar, flat_gravel, copper) | `tiling_texture/c_roof_<rodzaj>.dds`, źródło `mds/Models/tex_src/` |
| listy | `model/points.txt`, `tiling_texture/facades.txt`, `tiling_texture/roofs.txt` (usunąć razem z paczką) |

## Paczka `ps2_rail` (cały folder do usunięcia: `Source/assets/pack/ps2_rail/`)
Skrypt: `Tools/ps2_rail.py`. `c_semaphore` (semafor świetlny stacyjny), `c_semaphore_dwarf` (tarcza manewrowa niska): `model/<nazwa>/<nazwa>.glb/.png/.dds`, `.blend` w `mds/Models/blend/`, podglądy `mds/Models/preview/`.

## Jak usunąć wszystko
1. Foldery `Source/assets/pack/ps2_industry/`, `ps2_buildings/` i `ps2_rail/` oraz ich wiersze w `Source/assets/pack/SOURCES.md`.
2. Pliki `c_*` w `mds/Models/blend/`, `mds/Models/preview/` i cały `mds/Models/tex_src/`.
3. `Tools/ps2_industry.py`, `Tools/ps2_buildings.py`, `Tools/ps2_rail.py`.
4. Jeśli jakaś stacja (`.stn`) używa tych propów (`prop c_...`), usuń te linie.
