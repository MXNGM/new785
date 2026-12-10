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
- Dźwięki per wariant pojazdu (np. inna syrena ST44-2137): teraz `sounds.txt` tylko z wariantu domyślnego.
- EZT / Impuls (odłożone przez właściciela): import dzieli folder `!=z` na człony (`impuls_31we-a`…), `.veh` z `ASSUMPTION` (moc z `Pmax`, siła 0,25 g); zostało: sterowanie zespołem, sprawdzenie w grze, czas importu (~200 s).
- Launcher: nie pozwalać stawiać składu, którego koniec wystaje poza koniec toru.
- LOD pojazdów: dalej niż ~300 m tylko pudło z wózkami (bez kabiny, wnętrza, drobnicy), dalej niż ~1 km prostopadłościan.
- Wydajność: „render CPU” ~16 ms na Wrocławiu przy 260 wywołaniach rysowania — zmierzyć Tracy, gdzie idzie czas (prawdopodobnie `submitScene` / pojazdy / scenografia, nie rysowanie).
