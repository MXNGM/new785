# Silniki spalinowe: dane do modów `.785.eng`

Trzy silniki na start. Wartości niepotwierdzone = `ASSUMPTION`. Nie zgaduj: brakujące dane zostaw puste i zapytaj właściciela.

| Nazwa moda | a8C22 - SM42 | 14D40 - ST44 | 2112SSF - SU45 |
|:--|:--|:--|:--|
| Producent | H. Cegielski Poznań | Kołomna (Kolomna Locomotive Works) | licencja Fiat (Fiat Grandi Motori, ASSUMPTION nazwa działu) |
| Suwy | 4 | 2 | 4 |
| Cylindry | 8, V 50° | 12 (układ nie podany; nazwa 14D40 sugeruje inną liczbę: `ASSUMPTION`, sprawdzić) | 12 (układ nie podany) |
| Średnica x skok | 220 x 270 mm | 230 x 300 (jednostki niepodane, ASSUMPTION mm) | 210 x ? (skok brak) |
| Pojemność | 81,6 l (10,2 l na cylinder) | ok. 150 l | 95,5 l |
| Doładowanie | turbosprężarka Napier HP 210/172 | dmuchawa Roots | turbosprężarka |
| Moc silnika | 588 kW (800 KM) | brak (lokomotywa: 1472 kW / 1970 KM na wale prądnicy, nie moc silnika) | brak (lokomotywa: 1300 kW / 1750 KM, ASSUMPTION ~moc silnika) |
| Obroty znamionowe | 1000 obr/min | brak (max 750) | brak (max 1500) |
| Obroty jałowe | 496 obr/min | brak | brak |
| Masa suchego silnika | 7400 kg | brak | brak |
| Zużycie paliwa | 224 g/kWh ±5% | 340 kg/h (lokomotywa) | 223 g/kWh |
| Prądnica | LSPa-740 (DC) | GP-312 | GP-846B1 (Dolmel, licencja Alstom) |
| Źródła | `tabor-dane/sm42.md` (DSU, WP) | en.wikipedia PKP_class_ST44, polot.net | en.wikipedia PKP_class_SU45 |

Pełne dane a8C22 (olej, woda, rozruch, ciśnienie sprężania, pompy, regulator Woodward PGEV): `tabor-dane/sm42.md`, sekcja Silnik.

Luki do uzupełnienia (z DTR/książki, w sieci niepewne) dla 14D40 i 2112SSF: moc silnika, obroty znamionowe i jałowe, masa, układ cylindrów, skok 2112SSF, krzywa momentu. Książka: B. Pokropiński, "Lokomotywy spalinowe produkcji polskiej", WKŁ 2009.

## Prądnice główne (dane z sieci 2026-12-16, niezweryfikowane w DTR, wszystko `ASSUMPTION`)

| Parametr | LSPa-740 (SM42) | GP-312 (ST44) | GP-846B1 (SU45) |
|:--|:--|:--|:--|
| Typ | DC, 8-biegunowa, kompensowana, obcowzbudna | DC, 10-biegunowa, obcowzbudna, wentylacja przymusowa | DC (Dolmel Wrocław, licencja Alsthom) |
| Obroty | 1000 | max 750 | 1500 |
| Moc ciągła | brak w karcie | 1270 kW (użyteczna na lokomotywie 1232 kW przy 20 °C) | 1450 kW (patrz uwaga) |
| Napięcie ciągłe | brak w karcie | 356 V (niższe) / 570 V (wyższe) | 725 V (max 1000 V) |
| Prąd ciągły | brak w karcie | 3570 A (przy 356 V) / 2230 A (przy 570 V) | 2000 A |
| Wzbudnica | LSWa-220, 80 V, 110 A, 8,8 kW | 20,6 kW, 165 V, 125 A (inne źródła: 16,5 kW, 150 V) | brak |
| Masa | brak | 7400 kg (podejrzane: tyle samo co sucha masa a8C22, do sprawdzenia) | brak |
| Źródła | `tabor-dane/sm42.md` | ru.wikipedia (Тепловоз М62), teplovoza.net/2-gp312.html, dieselloc.ru | polrails.net, jareks.zonk.pl (SU45), en.wikipedia PKP_class_SU45 |

Uwagi:
- GP-846B1: źródła podają 1450 kW, 725 V, 2000 A dla SU45/SU46 razem, a moc silnika SU45 to ok. 1250 kW (1700 KM). Prądnica nie może dawać więcej niż silnik, więc 1450 kW to prawdopodobnie moc znamionowa maszyny SU46 lub zapas. Nie używaj bez potwierdzenia.
- Silnik 2112SSF (SU45): moc znamionowa ok. 1700 KM (1250 kW), max 1500 obr/min, 12 cylindrów, silniki trakcyjne LSa-430 (260 kW jeden), przekładnia 19:64 (źródła: polrails, jareks).
- GP-312 ma dwa napięcia (356/570 V): to dwa stopnie pracy ciągłej (grupowanie silników trakcyjnych), nie dwa różne warianty maszyny (ASSUMPTION).

Decyzja właściciela 2026-12-16: brakujące wartości wpisujemy jako szacunki (+-), z oznaczeniem `ASSUMPTION szacunek`; konkretne liczby w `Work/work.md` pkt 6.
