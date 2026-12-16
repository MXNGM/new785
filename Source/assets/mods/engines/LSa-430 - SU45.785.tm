# Silnik trakcyjny LSa-430 z SU45: 260 kW jeden (polrails/jareks), 6 szt. Pozostale dane: szacunki.
name = LSa-430 - SU45
sounds = generated
info.type = szeregowy, komutatorowy  # LSa-430, dane z sieci
info.power_kw = 260  # polrails/jareks, niezweryfikowane w DTR
info.voltage_v = 600  # ASSUMPTION szacunek: pradnica GP-846B1 725 V (max 1000 V), polaczenie szeregowo-rownolegle
info.current_a = 481  # ASSUMPTION szacunek: P / (U x sprawnosc)
info.rated_rpm = 600  # ASSUMPTION szacunek: jak LSa-430 z SM42 przeskalowane
info.efficiency = 0.9  # ASSUMPTION szacunek: jak LSa-430 z SM42
info.max_voltage_v = 1000  # ASSUMPTION szacunek: max napiecie pradnicy 1000 V
info.start_current_a = 900  # ASSUMPTION szacunek: ok. 1.9 x prad ciagly (jak SM42)
info.max_rpm = 2200  # ASSUMPTION szacunek: jak LSa-430 z SM42
info.poles = 4  # ASSUMPTION szacunek
diesel.continuous_current = 0.55  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_rise_k = 110  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_tau_s = 600  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_trip_c = 160  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_reset_c = 130  # ASSUMPTION szacunek: jak LSa-430 z SM42
