# .785.tm (silniki trakcyjne)

Plik w `assets/mods/engines/`, nazwa `{silnik trakcyjny} - {lokomotywa}.785.tm`. Format jak `.785.eng` (`key = value`, `#` komentarz).

- `name`, `maker`, `sounds` (`generated` = dzwiek generowany z `info.rated_rpm`, patrz `Source/game/src/sound_synth.*`).
- `info.*`: dane opisowe i do ostrzezen: `power_kw`, `voltage_v`, `current_a`, `rated_rpm`, `efficiency` (praca ciagla), `hour_*` (godzinna), `max_voltage_v`, `start_current_a`, `max_rpm`, `poles`, `type`.
- Klucze symulacji (jedyne dozwolone `diesel.*`): `continuous_current`, `motor_rise_k`, `motor_tau_s`, `motor_trip_c`, `motor_reset_c`.

Liczba silnikow na pojezdzie: `traction_motors` w `.veh` (0 = po jednym na os; SM42 = 4).

Wybrany silnik (`applyTractionMotor`): ustawia parametry cieplne i ogranicza moc na szynie do `liczba x info.power_kw x 0.9` (ASSUMPTION: 10 % strat przekladni i kabli); moc silnika spalinowego i pradnicy dalej liczy `updateRailPower` (x 0.8, mniejsza z dwoch). Dla SM42 z `LSa-430 - SM42` zachowanie jazdy bez zmian (472 kW < 623 kW, te same parametry cieplne co w `sm42.veh`).

Ostrzezenie (`tractionMotorWarning`): napiecie pradnicy (najwieksza liczba z `info.voltage_v`) wieksze niz `info.max_voltage_v`; silniki ograniczaja moc ponizej mocy silnika spalinowego i pradnicy. Tylko ostrzezenie.

`.scn`: znak `~` po nazwie (spacje jako `+`), np. `sm42%a8C22+-+SM42&LSPa-740+-+SM42~LSa-430+-+SM42`.

Dane: LSa-430 SM42 z DSU (`tabor-dane/sm42.md`); ST44 ED-107 212 kW i ED-118A 305 kW z tabeli porownawczej z sieci, reszta oraz ED-107A i LSa-430 SU45 (260 kW) szacunki `ASSUMPTION szacunek`.
