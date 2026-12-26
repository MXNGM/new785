
## device (urządzenia kabiny, S3.6)
Powtarzalna linia: `device = <typ> <kontrolka> [lamp=<lampka>] [needs=battery,running] [minrpm=<obr/min>]`, do 8 na pojazd. Nazwy kontrolek i lampek = klucze kabiny z `.mmd` (`Model785::cabControls`, patrz `formats/785m.md`), dopasowanie po nazwie przy wczytaniu modelu kabiny (`DemoSim::bindCabControls`). Urządzenie działa, gdy kontrolka włączona (brak kontrolki w modelu = włączone) i spełnione `needs`/`minrpm`; lampka odzwierciedla stan.
- `blower`: dmuchawy silników trakcyjnych; gdy pojazd ma dmuchawy i żadna nie działa, silniki grzeją się 1,5 raza mocniej (`DieselState::motorBlowers`, `ASSUMPTION` 1,5). Pojazd bez dmuchaw (SM42) bez zmian.
- `heating`: ogrzewanie pociągu; na razie tylko stan i lampka (bez poboru mocy, bo nie znamy składu).
Przykład SU46 (wg `.fiz`: `MotorBlowersStart=Manual`, `HGeneratorMinRPM=696`; warunki start ASSUMPTION do czasu DTR): `device = blower motorblowersfront_sw lamp=i-motorblowers needs=battery,running`, `device = heating trainheating_sw lamp=i-trainheating needs=battery,running minrpm=696`.
