# Czego nie udało się zrobić

Tabela: co się nie udało, dlaczego i czego potrzeba. Uzupełnia Manager po weryfikacji pracy Developera (z `Work/cd.md`).

| Co | Dlaczego / czego trzeba | Etap |
|:---|:------------------------|:-----|
| SM42: prądnica, osłabianie pola, charakterystyka F(v), trakcja wielokrotna, SHP | Brakuje danych: potrzebna DTR SM42 w `Docs/Documentation/vehicles/` | S3.2 |
| Ukresy dla rozstawów innych niż 1435 mm | Brak danych | Kiedyś |
| Licencje: `buildings.zip`, URBAN, Metro_PSX, Retro Nature Pack, modele MaSzyny | Sprawdzić przed publikacją | S1 |
| Budynki z multipoligonów OSM są pomijane | Trzeba obsłużyć multipoligony w generatorze | S1 |
| Pompa paliwa SM42 i ST44 | Ich `.mmd` nie mają dźwięku `fuelpump`; potrzebny plik dźwięku od właściciela | S6 |
| Mostek międzywagonowy (`gangwayattach`) | Gra nie ma przejść między wagonami; najpierw mostki w składzie | Kiedyś |
| Ambient deszcz i burza, pora dnia | Najpierw pogoda i zegar w grze | S6 |
| Drzwi pasażerskie lokomotyw | Brak animacji w `.mmd`, brak wsiadania i peronów z pasażerami; razem z EZT i wagonami osobowymi | S3.2 |
| Przyciski kabiny bez systemu w grze (radio, antislip, fuse, dimheadlights, ogrzewanie, wentylatory, maxcurrent, brakeprofile) | Najpierw te układy w symulacji (kabina z danych) | S3.2 |
| Przeklikanie edytora, launchera, generatora i scenerii na Windows, pomiar 60 FPS na GTX 960 (Tracy) | Ręczne testy właściciela na tym sprzęcie | S7 |
| Drabinka rozjazdów na łuku | Plan zakłada prosty tor główny; trzeba torów równoległych po łuku (offset krzywej) i rozjazdów łukowych w `station_layout` | S4.1 |
