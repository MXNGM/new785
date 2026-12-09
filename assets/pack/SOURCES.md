# Paczki assetów

`assets/pack/<paczka>/<typ>/<plik>`. Typy: `tree`, `bush`, `grass` (źdźbła), `grass_texture` (podłoże),
`tiling_texture` (ściany, dachy), `texture` (drogi, perony, tor, szum), `prop`, `fence`, `model`.
Gra szuka assetu po typie i nazwie we wszystkich paczkach (kolejność nazw, pierwszy wygrywa: `game/src/asset_packs.hpp`).

| Paczka | Źródło (Downloads) | Zawartość | Licencja |
|---|---|---|---|
| `785` | własne (`tools/psx_models.py`, `make_grass.py`, `make_ballast.py`) | ławka, wiata, semafory, trawa, tłuczeń | własna |
| `tree_pack` | `tree_pack_1.1.zip` (`tools/tree_pack.py`) | drzewa, krzaki | do sprawdzenia |
| `buildings` | `buildings.zip` | fasady | brak pliku licencji |
| `metro_psx` | `Metro_PSX.rar` | dachy, perony, podkłady, szyny, podsypka | brak pliku licencji |
| `urban` | `URBAN.zip` | drogi, bok peronu | brak pliku licencji |
| `psx_waste` | `PSX-Waste.zip` (`tools/prop_pack.py`) | śmieci, beczki, kontener | do sprawdzenia |
| `fences` | `all_fences.zip` (`tools/prop_pack.py`) | płoty | do sprawdzenia |
| `sbs_noise` | `SBS - Noise Texture Pack - 128x128.rar` (Perlin_02) | szum makro | CC0 |
| `humanoid` | `Base Humanoid Mesh.zip` | postać gracza (FBX, T6) | do sprawdzenia |
