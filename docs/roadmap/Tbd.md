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
- EZT (odłożone przez właściciela; pojazd Impuls usunięty 2026-12-10, kopia w `assets/mods/_backup_vehicles_2026-12-10`): import dzieli folder `!=z` na człony (`impuls_31we-a`…), `.veh` z `ASSUMPTION` (moc z `Pmax`, siła 0,25 g); zostało: sterowanie zespołem, sprawdzenie w grze, czas importu (~200 s).
- Launcher: nie pozwalać stawiać składu, którego koniec wystaje poza koniec toru.
- Świat (T5): sceneria kafla budowana w wątku w tle (teraz ok. 0,4 s zacięcia, gdy kafel wchodzi w zasięg 2,5 km), nachodzenie scenerii sąsiednich kafli (obrysy OSM wychodzą poza złącza).
- Scenariusz bez żadnego składu (np. ręcznie napisany `.scn` tylko z `station`) wywala grę (segfault, także w starej ścieżce). Menu takiego nie tworzy; sprawdzić `applyScenario` / kamerę bez pociągu.
- Raytracing (preset „RTX”): cienie / odbicia / GI na RT; wymaga backendu Vulkan (VK_KHR_ray_tracing) albo DXR.
- Dym porządnie: realistyczny (miękkie cząstki z oświetleniem, opływanie pojazdów, kolor zależny od obciążenia, wiatr, rozwiewanie przy prędkości), ale tani dla FPS. Na razie dym jest uproszczony (600 kłębów, bez opływania), suwaki tylko w debugu (F1).
