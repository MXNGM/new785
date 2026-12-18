# done.md: zrobione przez Modelarza

## 2026-12-18: zestaw Przemysł, styl PS2 (San Andreas)
Zlecenie przerobione na życzenie właściciela: nie PS1, tylko PS2 (GTA SA). Skrypt `Tools/ps2_industry.py` (Blender 5.3.1 w tle; własne UV, tekstury malowane numpy: cegła z fazą i zabrudzeniem, blacha falista, okna z odbiciem, rdza, zacieki; gładkie normalne na walcach; filtr liniowy + mipmapy, bez ditheringu i bez 15-bit). Wyniki: `Source/assets/pack/ps2_industry/model/<nazwa>/` (`.glb`, `.png`, `.dds` BC1), `.blend` w `mds/Models/blend/`, podglądy 2 ujęcia `mds/Models/preview/<nazwa>_view.png`, `_view2.png`.

| Nazwa | Trójkąty | Tekstura | Wymiary x y z [m] |
|:--|:--|:--|:--|
| c_hall_sawtooth | 1070 | 512 | 30,6 x 9,6 x 21,8 |
| c_warehouse | 422 | 512 | 26,6 x 7,6 x 15,4 (rampa, schodki, daszek, skrzynie) |
| c_container20 / _blue / _grey | 272 | 512 (atlas 3 kolorów) | 2,46 x 2,59 x 6,16 |

Budżety PS2 to ASSUMPTION (SA: budynki ok. 500-3000 trójkątów, tekstury 128-512). Test w grze NIE wykonany (tylko eksport i render Workbench). Poprzednia wersja PS1 (`psx_industry`) usunięta.

Nazwy z prefiksem `c_` (assety AI), lista do usunięcia: `mds/Models/claudeAssets.md`.

## 2026-12-18: paczka ps2_buildings (zlecenie PLAN z `task.md`)
Skrypt `Tools/ps2_buildings.py`. `c_chimney`, `c_silo`, `c_tank` przebudowane w częściach `base`/`shaft`/`top` i przeniesione z `ps2_industry` do `ps2_buildings/model/` (stare usunięte). Zmiana względem wersji "jednolitej": schody zbiornika zastąpiła drabinka (schody nie skalują się z `shaft`).

| Asset | Trójkąty | Tekstury | Wymiary x y z [m] |
|:--|:--|:--|:--|
| c_chimney | 536 | atlas 256 + shaft 256x128 (tile 6 m) | 3,0 x 30 x 3,0 |
| c_silo | 636 | atlas 256 + shaft 256x64 (tile 3,4 m) | 6,2 x 17,6 x 7,0 |
| c_tank | 834 | atlas 256 + shaft 256x64 (tile 2,57 m) | 10,2 x 9,6 x 11,0 |
| c_roof_chimney | 78 | 128 | 0,9 x 2,0 x 0,9 |
| c_roof_vent | 118 | 128 | 0,8 x 1,2 x 0,8 |
| c_roof_dormer | 11 | 128 | 1,7 x 1,7 x 1,7 |
| c_roof_skylight | 14 | 128 | 1,4 x 0,45 x 2,0 |
| c_roof_ac | 66 | 128 | 1,0 x 0,9 x 0,7 |
| c_roof_antenna | 212 | 128 | 1,0 x 3,2 x 1,1 |

Elewacje: 11 atlasów 1024 x 576 (`c_facade_<klasa>`, układ 4 x 3 komórki 256 x 192 px), dachy: 8 tekstur 256 x 256 (`c_roof_<rodzaj>`), listy `facades.txt`, `roofs.txt`, `points.txt`. Test w grze nie wykonany (podpina DEV, `needs_dev.md`). Budżet liczb i układ plików: ASSUMPTION tam, gdzie PLAN nie podał (format `roofs.txt`, lista rodzajów dachów).

## 2026-12-18: obiekty punktowe (ps2_buildings, work.md pkt 4)
| Asset | Trójkąty | Tekstura | Wymiary x y z [m] |
|:--|:--|:--|:--|
| c_water_tower | 630 | atlas 256 + shaft 256x64 | 10 x 27,3 x 10 |
| c_power_tower | 1652 | atlas 128 + shaft 128 | 10,6 x 31,4 x 5,3 |
| c_mast | 980 | atlas 128 + shaft 128 | 5,2 x 36 x 3,2 |
| c_crane | 1150 | atlas 128 + shaft 128 | 6 x 39,9 x 32 (z wysięgnikiem) |
| c_street_lamp | 138 | atlas 128 + shaft 64 | 0,4 x 8,75 x 2,5 |
| c_power_pole | 352 | atlas 128 + shaft 64x128 | 2,2 x 9,8 x 0,6 |
| c_transformer | 330 | 256 (bez skalowania) | 3,6 x 4,2 x 2,6 |
`points.txt` ma teraz 10 wpisów (komin, silo, zbiornik + powyższe). Test w grze niewykonany.

## 2026-12-18: semafor 1:1, wersja 2 (zaokrąglona, styl PS2/PS3) (ps2_rail)
Pierwsza wersja była kanciasta; przebudowa: zaokrąglone rogi tarczy i komór, kołnierze i szkła soczewek (kopułki), daszki jak pół-rury, słup z pierścieniami spawów i kołnierzem fundamentu, skrzynka przyłączeniowa, kabel, drabinka z koszem, pomost z balustradą i wspornikami. Tekstura 1024: lakier z odpryskami, rdza, zacieki, soczewki Fresnela. Wymiary jak w MaSzynie (tarcza 594 x 2000 mm, soczewka 205 mm, rozstaw 350 mm, daszki 550 mm).
| Asset | Trójkąty | Tekstura | Wymiary [m] |
|:--|:--|:--|:--|
| c_semaphore | 4956 | 1024 | 0,77 x 6,33 x 1,53 |
| c_semaphore_dwarf | 980 | 1024 | 0,44 x 1,28 x 0,61 |
Lampy osobnymi węzłami glb (`needs_dev.md`). Nie sprawdzono w Ie-1: pas świetlny.
