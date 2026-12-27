# Paczki assetów

`assets/pack/<paczka>/<typ>/<plik>`. Typy: `tree`, `bush`, `grass` (źdźbła), `grass_texture` (podłoże),
`tiling_texture` (ściany, dachy), `texture` (drogi, perony, tor, szum), `prop`, `fence`, `model`,
`player_character` (postacie gracza ze szkieletem), `player_animation` (animacje postaci), `ambient` (dźwięki otoczenia), `footstep` (kroki, podfolder = nawierzchnia).
Gra szuka assetu po typie i nazwie we wszystkich paczkach (kolejność nazw, pierwszy wygrywa: `game/src/asset_packs.hpp`).

| Paczka | Źródło (Downloads) | Zawartość | Licencja |
|---|---|---|---|
| `785` | własne (`tools/psx_models.py`, `make_grass.py`, `make_ballast.py`) | ławka, wiata, semafory, trawa, tłuczeń | własna |
| `ps2_industry` | własne (`Tools/ps2_industry.py`, Blender) | `model`: hala pilasta, magazyn, kontener 20' (3 kolory); styl PS2 (San Andreas), tekstury 256-512 px, filtr liniowy | własna |
| `ps2_buildings` | własne (`Tools/ps2_buildings.py`, Blender) | `model`: komin, silo, zbiornik w częściach `base`/`shaft`/`top` (+ `points.txt`), elementy dachów; `tiling_texture`: elewacje 11 klas (`facades.txt`), dachy 8 rodzajów (`roofs.txt`); styl PS2 | własna |
| `ps2_rail` | własne (`Tools/ps2_rail.py`, Blender) | `model`: semafor świetlny stacyjny, tarcza manewrowa niska (styl PS2, lampy jako osobne węzły) | własna |
| `kenney_industrial` | Kenney "City Kit Industrial" 2.0 (https://opengameart.org/content/city-kit-industrial, kenney_city-kit-industrial_2.0.zip, 5,0 MB, pobrano 2026-12-27) przez `Tools/kenney_pack.py` | `prop`: kontenery a/b/c (`shipping_container_*`), zbiorniki `detail_tank`, `detail_tank_large`; skala x2, tekstura colormap do DDS 128 px | CC0 |
| `kenney_retro_urban` | Kenney "Retro Urban Kit" 2.0 (https://opengameart.org/content/retro-urban-kit, kenney_retro-urban-kit.zip, 2,2 MB, pobrano 2026-12-27) przez `Tools/kenney_pack.py` | `prop`: `pallet`, `pallet_small` (x1,2), `detail_dumpster_closed` (x3) | CC0 |
| `tree_pack` | `tree_pack_1.1.zip` (`tools/tree_pack.py`) | drzewa, krzaki | do sprawdzenia |
| `buildings` | `buildings.zip` | fasady | brak pliku licencji |
| `metro_psx` | `Metro_PSX.rar` | dachy, perony, podkłady, szyny, podsypka | brak pliku licencji |
| `urban` | `URBAN.zip` | drogi, bok peronu | brak pliku licencji |
| `psx_waste` | `PSX-Waste.zip` (`tools/prop_pack.py`) | śmieci, beczki, kontener | do sprawdzenia |
| `fences` | `all_fences.zip` (`tools/prop_pack.py`) | płoty | do sprawdzenia |
| `sbs_noise` | `SBS - Noise Texture Pack - 128x128.rar` (Perlin_02) | szum makro | CC0 |
| `humanoid` | `Base Humanoid Mesh.zip` | postać gracza (FBX, T6) | do sprawdzenia |
| `baseplayer` | `Characters_psx_1.2.zip` (tylko `Models/Rig` + `Textures`) | `player_character`: 138 postaci PSX (Male, Female, Killer_M), FBX, szkielet Mixamo (33 kości), ok. 870 trójkątów, tekstury PNG | brak pliku licencji, do sprawdzenia |
| `baseanim` | `Universal Animation Library[Standard].zip` (Quaternius, tylko `.glb`) | `player_animation`: 43 animacje (chód, bieg, sprint, kucanie, skok, siadanie, interakcja…), szkielet UE (65 kości); `_RM` = z root motion | CC0 |
| `untamed_nature` | `Untamed_Nature_Free Sounds.zip` (alex_jauk, itch.io / Pixabay) | `ambient`: 10 dźwięków natury MP3 (ptaki, pszczoły, deszcz i burza, ognisko, las) | darmowe także komercyjnie, bez odsprzedaży samych plików; podpis mile widziany (`readme.md`) |
| `footsteps` | `drive-download-20261209T194925Z-1-001.zip` (od właściciela) | `footstep/<nawierzchnia>/NNN.ogg`: 169 kroków, po ok. 21 na carpet, dirt, floor, gravel, snow, tiles, water, wood | brak pliku licencji, do sprawdzenia |

## soft_skies
- „Soft Skies” (Sheetwise Studio), CC0 1.0. 11 nieb equirect 2048×1024 → `sky/*.dds` 1024×512 BC1 (`texcook`).
  `sky/sky.txt`: położenie słońca (odczytane z obrazów) i kolory horyzontu/zenitu (liniowe), dla mgły i światła.

## retro_nature
- `retro_nature_pack.zip` (ElegantCrow, od właściciela): krzaki `bush01`–`08` (`bush/bushes.txt`) i trawa `grass01`–`09`, `grass_bush` (`grass/grass.txt`), tekstury letnie w atlasie `bush/nature.dds`.
  Z `tools/retro_nature.py`. W README brak licencji (tylko prośba o wsparcie autora), do sprawdzenia przed publikacją.
