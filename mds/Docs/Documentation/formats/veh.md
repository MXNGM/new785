
## device (urządzenia kabiny, S3.6)
Powtarzalna linia: `device = <typ> <kontrolka> [lamp=<lampka>] [needs=battery,running] [minrpm=<obr/min>] [scale=<0..2>] [power_kw=<kW>]`, do 8 na pojazd. Nazwy kontrolek i lampek = klucze kabiny z `.mmd` (`Model785::cabControls`, patrz `formats/785m.md`), dopasowanie po nazwie przy wczytaniu modelu kabiny (`DemoSim::bindCabControls`). Urządzenie działa, gdy kontrolka włączona (brak kontrolki w modelu = włączone) i spełnione `needs`/`minrpm`; lampka odzwierciedla stan.
- `blower`: dmuchawy silników trakcyjnych; gdy pojazd ma dmuchawy i żadna nie działa, silniki grzeją się 1,5 raza mocniej (`DieselState::motorBlowers`, `ASSUMPTION` 1,5). Pojazd bez dmuchaw (SM42) bez zmian.
- `heating`: ogrzewanie pociągu; gdy włączone i do pojazdu doczepiony jest choć jeden inny pojazd, zabiera `power_kw` mocy na szynie (`TrainVehicle::auxPower`, `ASSUMPTION`: pełna moc znamionowa, np. SU46 440 kW z `HeatingP`).
- `antislip`: gdy włączone, siła trakcyjna jest trzymana na granicy przyczepności i koła nie wpadają w poślizg (`TrainVehicle::antislip`). SU46: przycisk `antislip_bt` jest w `.mmd` zakomentowany, więc urządzenia nie ma.
- `maxcurrent`: ogranicznik prądu; gdy włączony, siła trakcyjna mnożona przez `scale` (`forceLimit`, `ASSUMPTION`: brak danych `ImaxHi`).
- `brakeprofile`: profil hamulca (G/R); gdy włączony, siła hamowania mnożona przez `scale` (`brakeScale`). SU46: G 0,85, R 1,15 (`ASSUMPTION`).
- `radio`: radio włączone (`TrainVehicle::radioOn`). `radiostop`: naciśnięty przy włączonym radiu zatrzaskuje hamowanie nagłe całego składu do zatrzymania (`radioStop`, jak czuwak) i uruchamia pętlę dźwięku `radiostop`.
- Inne typy (np. `compressor`, `compressor`) dają na razie tylko stan i lampkę.
Przykład SU46 (wg `.fiz`: `MotorBlowersStart=Manual`, `HGeneratorMinRPM=696`; warunki start ASSUMPTION do czasu DTR): `device = blower motorblowersfront_sw lamp=i-motorblowers needs=battery,running`, `device = heating trainheating_sw lamp=i-trainheating needs=battery,running minrpm=696`.
