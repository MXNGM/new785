# Modelowanie PSX: zasady z sieci i z projektu 785

Źródła w sieci (porady, nie normy; część to strony sprzedawców paczek, liczby traktuj jako punkt wyjścia): Lowbit Lab (lowbitlab.github.io/blender-ps1-style), 3D AI Studio (blog PS1 graphics), Spellfist 3D (devlog tumblr), lowpoly3d.com (PS1 low poly), Godot PSX demo (MenacingMecha), PSXify Blender, PSX Retro Tools (fawkek, itch.io). Co ludzie radzą i w czym są zgodni:

## 1. Co daje wygląd PS1 (wspólna rada)
1. **Mała liczba trójkątów + sylwetka.** "Jeśli nie dodaje do sylwetki, nie modeluj." Szczegół maluj w teksturze, nie modeluj.
2. **Małe tekstury, filtr najbliższy (bez wygładzania), stały texel density.** 32/64/128 px; nie mieszaj skrzyni 512 px ze ścianą 64 px.
3. **Światło wypalone w teksturze** (albo kolory wierzchołków). Brak normalmap przy twardych pikselach.
4. **Chropowate, lekko brudne kolory**, nie czyste nasycone (czyste = nowoczesny low poly).
5. **Efekty w shaderze, nie w modelu:** snapping wierzchołków, afiniczne mapowanie, dither, mgła, niska rozdzielczość. W 785 są w grze (`psxSnap` w `mesh.vert`, dither w `tonemap.frag`), modeler tego nie symuluje.
6. **Siatka:** pudełka i walce 6-8 boków, bez bevelów, bez Subdivision Surface, flat shading. Decimate tylko na pierwszy szkic, bo daje długie cienkie trójkąty, które psują teksturę.
7. **Długie ściany i podłogi dziel** na kilka segmentów (afiniczne mapowanie "pływa" na dużych trójkątach); "extra edge loops" tam, gdzie tekstura się krzywi.
8. **UV:** wyrównane do pikseli, prostokątne wyspy, linie proste na teksturze mają zostać proste na modelu (UV checker). Podział tekstury na małe palety (ok. 8-16 kolorów na fragment) jak w MGS; cały atlas ok. 100-120 kolorów.
9. **Dithering / ograniczona paleta 15-bit** (jak PS1) ukrywa banding; paleta spójna w całej paczce.
10. **Przezroczystość:** dither (screen-door) lub alpha test, nie miękki blend.
11. **Typowe błędy:** Subdivision, mieszany texel density, bevele, wysokie rozdzielczości "bo się mieści", normalmapy, czyste kolory, decimate bez poprawek, poleganie na pliku glb, że niesie filtr (ustaw w grze).

## 2. Budżety (wartości z sieci + ASSUMPTION dla 785, do potwierdzenia przez właściciela)
| Obiekt | Trójkąty | Tekstura | Źródło/uwaga |
|:--|:--|:--|:--|
| Mały rekwizyt (beczka, skrzynia, kosz) | 12-100 | 32-64 px | sieć |
| Rekwizyt torowiska (ławka, semafor, latarnia) | 50-300 | 64 px | sieć + istniejące `pack/785/prop` |
| Mały dom, kiosk, garaż | 100-400 | 64-128 px (fasady z atlasu) | ASSUMPTION |
| Hala, magazyn, fabryka | 150-600 | 128 px, kafle 64 px | ASSUMPTION |
| Komin, silos, zbiornik (walec 8 boków) | 40-250 | 64 px | ASSUMPTION |
| Wagon towarowy | 600-2000 | 128-256 px (pojazdy: 256 to decyzja właściciela) | ASSUMPTION |
| Lokomotywa, EZT (zewnątrz) | 1500-5000 | 256 px | ASSUMPTION |
| Kabina maszynisty | 1500-4000 | 256 px | ASSUMPTION (widoczna z bliska, dużo kontrolek) |
Ogólny budżet gry: VRAM <= 1,5 GB (GTX 960 2 GB), klatka 16,6 ms, mało wywołań rysowania: łącz materiały w jeden atlas na obiekt, powtarzalne elementy jako instancje.

## 3. Konwencje projektu 785 (obowiązkowe)
- Układ: **Y w górę, +Z = kierunek jazdy pojazdu, X w bok**, prawoskrętny; jednostki **metry**; pojazd: **Y=0 na główce szyny**; obiekty scenerii stoją na y = 0.
- Pojazd (jak MaSzyna / `E3D_IMPORT_dF.md`): koła osobnymi submodelami z jednolitym prefiksem (np. `wheel01`, obrót wokół lokalnej osi X), wózki `bogie1`/`bogie2` (skręt wokół osi pionowej), sprzęgi `coupler1_on/off`, `coupler2_on/off`, emitery dymu `smokesource*`, lampy `*_on`/`*_off`, pozycja maszynisty `driver1sitpos`, kontrolki kabiny nazwane funkcją (`brakectrl`, `dirkey`, `*_bt` przycisk, `*_sw` przełącznik, `i-*` lampka). Origin (pivot) każdej ruchomej części w jej osi obrotu.
- Teksturowanie: PNG -> DDS przez `texcook` (BC1/BC3), tekstury obok modelu; nazwa `<nazwa>.glb` + `<nazwa>.png`/`.dds`. Kolory wierzchołków: nie polegaj (ASSUMPTION: loader glb nie czyta COLOR_0, sprawdź przed użyciem); cieniowanie maluj w teksturze.
- Format: rekwizyty i budynki `.glb` w `assets/pack/<paczka>/<typ>/<nazwa>/`; typy: `prop`, `model`, `tiling_texture`, `texture` (zob. `Source/assets/pack/SOURCES.md`). Pojazdy: mod w `assets/mods/vehicles/<nazwa>/` (`.veh` + `model/`); modele i tekstury pociągów poza gitem i release (RULES).
- Licencje: własne modele własne; cudze tylko CC0 lub z zapisem źródła i licencji w `SOURCES.md`.

## 4. Narzędzia w repo i środowisko
- **Blender jest zainstalowany:** `D:\SteamLibrary\steamapps\common\Blender\blender.exe` (Blender 5.3.1, Steam; sprawdzone: `-b --python` działa, `bpy` 5.3.1, eksport glTF jest, Python 3.13). Skrypty modelujące uruchamiaj w tle: `blender.exe -b --python <skrypt.py> -- <argumenty>` (bez GUI), zapis `.blend` (`bpy.ops.wm.save_as_mainfile`) i eksport `.glb` (`bpy.ops.export_scene.gltf`, format GLB, +Y Up, modyfikatory zastosowane, skala w metrach, filtr tekstur Closest ustawiony w materiale). `trimesh`/`pygltflib` brak (niepotrzebne). Gotowe skrypty bez Blendera: `Tools/psx_models.py` (generuje `.glb` + paletę samym stdlib, pudełka z kolorami z palety), `Tools/psx_textures.py` (Pillow), `Tools/prop_pack.py`, `Tools/ps2_vehicle/` (E3D -> mniej trójkątów, małe tekstury), `texcook`. Modeler pisze skrypty generujące (stdlib + Pillow + numpy) w stylu `psx_models.py`, nowe modele jako dodatkowe wpisy.
- Blender już jest, nie instaluj niczego dodatkowego. Dodatki Blendera i biblioteki Pythona (`trimesh`, `pygltflib`) tylko za zgodą właściciela (RULES, nowe zależności: nazwa, wersja, licencja, rozmiar, po co).
- Weryfikacja: podgląd w grze (zrzut) albo render z Blendera (`-b`, `-o`, `-f 1`, kamera ortograficzna, 320x240 + skalowanie całkowite), liczba trójkątów (`len(mesh.polygons)` po triangulacji), rozmiary tekstur, test wczytania glb. Dodatek Blendera do E3D: `Tools/blender/io_import_e3d.py`.

## 5. Styl PS2 (decyzja właściciela 2026-12-18)
Modele scenerii mają być w stylu **PS2 / GTA San Andreas**, nie PS1: ok. 400-1800 trójkątów na budynek, tekstury 256-512 px z filtrem liniowym i mipmapami, malowany detal (cegła, okna z odbiciem, rdza, zacieki), gładkie normalne na walcach, prawdziwa geometria detali (schody, barierki, pilastry, parapety). Referencja: `Tools/ps2_industry.py`. Zasady 1-3 z sekcji 1 (mała liczba trójkątów, 32-128 px, filtr najbliższy) dla scenerii nie obowiązują; układ osi i jednostki z sekcji 3 tak.
