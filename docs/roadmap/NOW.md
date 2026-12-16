# NOW: priorytet teraz

Kolejka od góry. Zrobione → skrót do `DONE.md`, usuń stąd. Nie da się → `CD.md`.

1. **Generator: granice sąsiednich stacji na mapie:** przy dogenerowaniu stacji do świata (np. Ząbkowice do Zagłębia) pokazać obszary (`assets/osm/*.geojson`) i tory innych stacji; punkty wielokąta przyciągają się do granicy sąsiada, żeby kafle pasowały bez ręcznego dopasowania.
2. **Szybszy import E3D:** pomiar, gdzie idzie czas (parsowanie, tekstury DDS, kompresja PS1 w Pythonie); wiele wątków (tekstury, warianty, człony EZT równolegle); kompresja PS1 przepisana z Pythona na C++, jeśli to ona spowalnia.
3. **Budynki z wielokątów OSM:** generator buduje budynki z prawdziwego obrysu (polygon) zamiast prostokąta; rozpoznaje, który jest przemysłowy (`building=industrial/warehouse/factory`, `landuse=industrial`, `man_made`), a który mieszkalny/usługowy, i dobiera model/teksturę. Po zmianie generatora przegenerować wszystkie mapy (z podziałem na chunki); jeśli trzeba pobrać ponad 10 MB danych, najpierw zapytać właściciela.
4. **Nowe paczki assetów do budowania** (w `Downloads`): `PSXBuildings.zip`, `3D Retro Plumbing & Wiring.zip`, `PSX_Style_Cars_by_GGBot_(August2023).zip`, `Industrial_exterior_v1.zip`, `Buildings.rar`, `FreeIndustrialAssets.rar`; strony: godgoldfear.itch.io/psx-industrial-environment-asset-pack, bowley3d.itch.io/psx-industrial-area-pack, ggbot.itch.io/psx-style-cars. Sprawdzić licencje (`assets/pack/SOURCES.md`), przerobić narzędziem z `tools/` na `.glb` + `.dds` i dodać do edytora (Budynki / Detale) oraz do generatora (budynki przemysłowe, samochody przy drogach).
5. **Peron w Zawierciu się nie wygenerował:** sprawdzić dane OSM (`railway=platform`, `public_transport=platform`, obrys vs linia) i generator peronów.
6. **Wygląd torów:** tekstury szyn, podkładów i tłucznia dopasować do stylu reszty (PSX, ostrzejsze, mniej „rozmytego” szarego paska).
7. **Złącza w świecie:** końce torów dociągnięte bliżej niż 1 m są łączone wprost (rozstaw torów w stacjach bywa różny, np. 4,0 i 4,5 m); zrobić wyrównanie łagodnym łukiem zamiast skoku. W „Testowym Świecie” zostały dwie szczeliny 0,01 i 0,09 m.
8. **Bake save dalekich atrap:** atrapy do 8 km liczą się teraz w tle przy jeździe; przy dużych mapach dodać w edytorze „zapis z atrapami” (gotowe niskie LOD każdego kawałka w pliku obok stacji, także wyżej niż 5 km dla widoku z góry). Generator przy wyborze za dużego obszaru proponuje podział na kilka stacji ze złączami i gotowym `.wld`.
9. **„Nowa jazda”: wczytywanie świata w tle** (mapa świata w menu składa się teraz ok. 1 s w tej samej klatce).
