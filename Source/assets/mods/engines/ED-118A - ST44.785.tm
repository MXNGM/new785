# Silnik trakcyjny ED-118A z ST44: 305 kW wg tabeli porownawczej z sieci. Pozostale dane: szacunki.
name = ED-118A - ST44
sounds = generated
info.type = szeregowy, komutatorowy  # ED-118A, dane z sieci
info.power_kw = 305  # dane z sieci (tabela porownawcza 311D / ST44)
info.voltage_v = 500  # ASSUMPTION szacunek
info.current_a = 678  # ASSUMPTION szacunek: P / (U x sprawnosc)
info.rated_rpm = 585  # ASSUMPTION szacunek
info.efficiency = 0.9  # ASSUMPTION szacunek
info.max_voltage_v = 600  # ASSUMPTION szacunek: max napiecie pradnicy 570 V
info.start_current_a = 1300  # ASSUMPTION szacunek: ok. 1.9 x prad ciagly
info.max_rpm = 2000  # ASSUMPTION szacunek
info.poles = 4  # ASSUMPTION szacunek
diesel.continuous_current = 0.55  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_rise_k = 110  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_tau_s = 600  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_trip_c = 160  # ASSUMPTION szacunek: jak LSa-430 z SM42
diesel.motor_reset_c = 130  # ASSUMPTION szacunek: jak LSa-430 z SM42
