# Handoff Modelarza (2026-12-18)

- Rola MODEL utworzona 2026-12-18. Wiedza: `Docs/Documentation/modeling/guide_aF.md` (research z sieci + konwencje 785).
- Środowisko: **Blender 5.3.1 jest:** `D:\SteamLibrary\steamapps\common\Blender\blender.exe` (sprawdzone: `-b --python` działa, `bpy`, eksport glTF). Modele buduj skryptami `bpy` w tle (`blender.exe -b --python skrypt.py`), zapisuj `.blend` (źródło do poprawek właściciela, `Models/blend/`) i eksportuj `.glb`. Proste rekwizyty także `Tools/psx_models.py` (stdlib); tekstury Pillow + `texcook`. Biblioteki i dodatki Blendera tylko za zgodą właściciela.
- Gra: `psxSnap` w `mesh.vert`, dither w `tonemap.frag`, tekstury <= 128 px (pojazdy 256), VRAM <= 1,5 GB.
- Otwarte pytania do właściciela: budżety trójkątów pojazdów (ASSUMPTION w guide), czy loader glb ma czytać kolory wierzchołków, licencje paczek z `Downloads` (PSXBuildings, Industrial_exterior, FreeIndustrialAssets, Buildings: brak plików licencji).
- Pierwsze zlecenie (test roli, 2026-12-18): zestaw Przemysł, 6 modeli (komin, silos, zbiornik, hala pilasta, magazyn, kontener), zob. `Models/task.md`. Podgląd do Blendera: `Models/preview/` (.glb + .png).

- Etap 2 (2026-12-18): zestawy modułowe pod automatyczne budynki generatora: elewacje 11 klas, dachy, elementy dachów, obiekty punktowe z częściami `base/shaft/top`: `Models/task.md`. Styl PS2 (guide sekcja 5).
