# dyn (`Source/engine/dyn`): pojazdy i pociąg
Pliki: vehicle_def (`VehicleDef`), vehicle_io (`.veh`), train, train_system (krok pociągu `stepTrain`, koniec toru zatrzymuje skład), chain (sprzęgi, luzy), air_brake (hamulec zespolony: FV4a, rozrządy, przewód główny), diesel_electric (rozruch, wzbudzenie, `power_exponent`, `hyperbola_speed_ms`), fiz_import (`.fiz` -> `.veh`; `MaxBP`/`TareMaxBP`, siła = 0,15 x nacisk klocków `ASSUMPTION`).
Zasady: fizyka 1D wzdłuż toru, 60 Hz, podzespoły osobno. Poślizg: na suchej szynie nominalna siła nie daje poślizgu (`tractiveEffort`).
Naprawa hamulców: `785.exe --fix-brakes <fiz> <veh>`.
Plan: kabina z danych, napęd elektryczny (S3.2), siły w łuku, wykolejenia (S8).
