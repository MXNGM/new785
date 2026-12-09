# Tbd: kiedyś zrobimy

- **Paczki assetów:** struktura już jest (`assets/pack/<paczka>/<typ>/`, typy: tree, bush, grass, grass_texture,
  tiling_texture, texture, prop, fence, model). Do zrobienia: `assetlist.json` w paczce (lista assetów z kategorią),
  plik `.asp` (= zip) i przycisk „Dodaj assetpack” w grze/launcherze: rozpakowuje do `assets/pack/<nazwa>/`.
- Dokumentacja formatów: `docs/dokumentacja/*.md` (puste, do uzupełnienia).
- Skrzyżowania torów i rozjazdy krzyżowe (węzeł „crossing”), klotoida, obrotnica, podkład (ortofoto) w edytorze.
- Siły w łuku z niedoboru przechyłki, pochylenie pudła, przechyłka w `.stn`, łuki pionowe.
- Wykolejenia i uszkodzenia, pogoda i pora dnia, rozwinięta przyczepność.
- Wąski tor 785 (WLs150, Lxd2), inne rozstawy, kolejne pojazdy 1435, Vulkan.
- Mapa wysokości (NMT), nasypy i przekopy.
- Płoty: bramy, słupki, narożniki; drzewa stref omijają płoty i rekwizyty.
- Mody etap 2 (paczki modeli) i 3 (skrypty).
- **Dźwięki otoczenia**: ambient z `assets/pack/untamed_nature/ambient/` (ptaki, las, deszcz,
  burza): pętle z przenikaniem według pory dnia, pogody i otoczenia (las vs stacja), ciszej w kabinie.
- Kabina SM42: podświetlenie przyrządów (zielona/żółta poświata haslera i manometrów) jako światło włączane przełącznikiem (`instrumentlight_sw`, `i-instrumentlight` w `.mmd`).
- Dźwięki: brakujące dźwięki MaSzyny, lepsze hamowanie, piasecznica (`sand:` w `.mmd`), przełączniki kabiny (`soundinc/sounddec`).
- Kabina: przyciski START, STOP, CZUWAK itd. mają się wciskać w modelu 3D przy kliknięciu (F3 i klik w kabinie): `main_on_bt`, `main_off_bt`, `security_reset_bt` (`mov` w `.mmd`).
