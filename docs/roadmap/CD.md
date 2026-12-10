# CD: nie dało się zrobić (powód → czego trzeba)

- SM42: prądnica, osłabianie pola, F(v), trakcja wielokrotna, SHP, `ASSUMPTION` w `diesel.*` → DTR SM42 w `docs/vehicles/`.
- Ukresy dla rozstawów ≠ 1435 → dane.
- Licencje: `buildings.zip`, URBAN, Metro_PSX, Retro Nature Pack, modele MaSzyny → sprawdzić przed publikacją.
- Budynki z multipoligonów OSM pomijane → obsługa multipoligonów.
- Pompa paliwa SM42/ST44: ich `.mmd` nie mają dźwięku `fuelpump` (SU45/SU46/SP45 mają i grają) → plik dźwięku od właściciela.
- Mostek (`gangwayattach`/`gengwaydetach`): gra nie ma przejść międzywagonowych → najpierw mostki w składzie.
- Ambient deszcz/burza i pora dnia (`rain_and_thunder`, `gentle_rain_forest`) → najpierw pogoda i zegar w grze.
- T0 drzwi: lokomotywy nie mają w `.mmd` animacji drzwi pasażerskich, a gra nie ma wsiadania/peronów z pasażerami → drzwi razem z EZT/wagonami osobowymi.
- T0 przyciski bez systemu w grze: radio (`radio*_sw`), `antislip_bt`, `fuse_bt`, `dimheadlights_sw`, ogrzewanie (`trainheating_sw`, `waterheater_sw`), wentylatory (`motorblowers*_sw`), `maxcurrent_sw`, `brakeprofile*_sw` → najpierw te układy w symulacji.
- T1 przeklikanie edytora/launchera/generatora/scenerii na Windows i pomiar 60 FPS na GTX 960 (Tracy) → właściciel (ręczne testy, ten sprzęt).
- T2 drabinka rozjazdów na łuku: plan drabinki zakłada prosty tor główny i proste tory równoległe → potrzeba torów równoległych po łuku (offset krzywej) i rozjazdów łukowych w `station_layout`.
