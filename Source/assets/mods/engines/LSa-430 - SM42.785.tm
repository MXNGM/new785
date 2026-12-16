# Silnik trakcyjny LSa-430 z SM42. Dane: DSU (Docs/Documentation/tabor-dane/sm42.md), 4 szt. szeregowo.
# Parametry cieplne przeniesione bez zmian z sm42.veh (zachowanie jazdy SM42 bez zmian).
name = LSa-430 - SM42
sounds = generated
info.type = szeregowy, komutatorowy, obca wentylacja  # DSU
info.power_kw = 173  # praca ciagla, DSU
info.voltage_v = 703  # praca ciagla, DSU
info.current_a = 272.5  # praca ciagla, DSU
info.rated_rpm = 475  # praca ciagla, DSU
info.efficiency = 0.903  # praca ciagla, DSU
info.hour_power_kw = 170  # praca godzinna, DSU
info.hour_voltage_v = 620  # DSU
info.hour_current_a = 310  # DSU
info.hour_rpm = 410  # DSU
info.hour_efficiency = 0.884  # DSU
info.max_voltage_v = 800  # DSU
info.start_current_a = 556  # prad rozruchowy (zwarcia), DSU
info.max_rpm = 2200  # DSU
info.poles = 4  # ASSUMPTION szacunek: silnik komutatorowy trakcyjny, 4 bieguny
diesel.continuous_current = 0.55  # przeniesione z sm42.veh (wartosc z .veh, DSU podaje 272.5/556 = 0.49)
diesel.motor_rise_k = 110  # przeniesione z sm42.veh (wartosc z .veh, DSU podaje 272.5/556 = 0.49)
diesel.motor_tau_s = 600  # przeniesione z sm42.veh (wartosc z .veh, DSU podaje 272.5/556 = 0.49)
diesel.motor_trip_c = 160  # przeniesione z sm42.veh (wartosc z .veh, DSU podaje 272.5/556 = 0.49)
diesel.motor_reset_c = 130  # przeniesione z sm42.veh (wartosc z .veh, DSU podaje 272.5/556 = 0.49)
