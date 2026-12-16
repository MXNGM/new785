# Propozycja: import pojazdów z MaSZyny (wersja 2)

Stan na 2026-12-16. Analiza tylko do odczytu; w `I:\MaSZyna` nic nie zmieniono.
Przejrzane próbki: SM42 (`sm42_v1`), EP07 (`ep07_v1`), Eaos (`412w_v1`), 110Ac (`110a_v2`),
6Dg (`6dg_v1`), Impuls (`impuls_v1`). To nie jest przegląd całego folderu.

## 1. Problemy

| Problem | Przyczyna |
|---|---|
| Czasem złe lub krzywe tekstury | niepotwierdzona, hipotezy w § 3.1 |
| Brak elektrowozów i EZT | blokada w `game/src/import_panel.cpp`; symulacja nie ma napędu elektrycznego |
| 6Dg | zablokowany w panelu („import się wywala”), przyczyna do zbadania |
| Brak ładunków | importer i `VehicleDef` ich nie znają (`fiz_import.cpp` czyta `Load:` i ignoruje) |
| Słaba obsługa nowszych pojazdów | brak ekranów (`pyscreen`), wielu członów i nowych typów napędu |

## 2. Jak pojazd jest zbudowany w MaSZynie

Folder pojazdu to zwykle kilka wariantów o wspólnych teksturach.

| Plik | Zawiera |
|---|---|
| `*.e3d` | modele: pudło, wnętrze low-poly, kabiny, ładunki |
| `*.mmd` (+`.inc`) | który model, wózki, pantografy, kabina, kontrolki, dźwięki, ekrany |
| `*.fiz` (+`.inc`) | fizyka: masa, hamulec, napęd, tabele, drzwi, ładunek |
| `*.mat`, `skins/`, `normals/` | materiały i malowania |
| `textures.txt` | opis malowań (przewoźnik, rewizja, autor) |

Pułapki:
- `include plik.inc p1 p2 end` podstawia parametry `(p1)`, `(p2)`. SM42 `6d.fiz` to prawie sam `include`.
- Pliki tekstowe są w cp1250, część ma BOM.
- Komentarze to `//` i `#`.

## 3. Co poprawić w obecnym imporcie

### 3.1 Tekstury (hipotezy do sprawdzenia)

1. `tryDds` w `e3d_import.cpp` szuka tylko `.dds`. Tekstura `.tga` lub `.png` kończy jako brakująca.
2. Teksturę kabiny resolver szuka najpierw w folderze głównego modelu, nie modelu kabiny.
   Przy podfolderach (EP07: `1xxx/`) może trafić na plik o tej samej nazwie.
3. `parseMat` zwraca jedną teksturę. Trzeba sprawdzić materiały z blokami (`winter: {}`) i wieloma slotami.
4. `docs/E3D_IMPORT.md` każe odwracać DDS w pionie, a decyzja z 2026-12-09 mówi, że UV nie odwracamy.
   Jeden z tych opisów jest nieaktualny i trzeba go poprawić.

Jak sprawdzić: importer zapisuje raport z listą „nazwa materiału → znaleziony plik”. Potem porównać
pojazd, który wychodzi źle, z widokiem w MaSZynie.

### 3.2 Elektryczne i EZT

- Napęd do dodania w `engine/dyn`: pantografy (ciśnienie, wysokość), napięcie sieci, wyłącznik szybki,
  przetwornica, sprężarka.
- Silniki szeregowe (EP07): `MotorParamTable`, `RList` (43 pozycje), boczniki, `Circuit`.
- Silniki asynchroniczne (Impuls): `EngineType=ElectricInductionMotor` z parametrami falownika.
- EZT: każdy człon ma własne `.fiz` i `.mmd`. Potrzebny opis składu (kolejność, sprzęgi, wspólne sterowanie),
  np. `.consist` importowany jako jeden pojazd.
- Kolejność: najpierw EP07 (jeden człon), potem EZT.

### 3.3 Nowsze spalinowe

- 6Dg: `DumbDE`, `MCPN=6`, hamulec `MHZ_K8P`. Trzeba uruchomić import pod debuggerem i znaleźć crash.
- `fiz_import.cpp` mapuje każdy nieznany kran na westinghouse'owski. Dodać krany `MHZ_*`.
- Ekrany pulpitowe (`pyscreen`) to skrypty Pythona. Na start statyczna tekstura, później własne ekrany
  opisane danymi.

## 4. Ładunki

Dane są już w MaSZynie.

**W `.fiz`:**
```text
Load: MaxLoad=52 LoadQ=tonns LoadAccepted=Mial1,...,piasek LoadMinOffset=-0.82,...,-0.49 LoadSpeed=1 UnLoadSpeed=0.1
```

| Skąd | Co |
|---|---|
| `412w_v1/*.e3d` | `mial1`, `mial2`, `mial5`, `wegiel3`, `wegiel4`, `zwir`, `piasek`, `stal`, `drewno`, `kable` |
| `110a_v2`, `.fiz` | `LoadAccepted=Passengers,Luggage`, `OverLoadFactor=1.5` |
| `impuls_v1/loads/` | `<wariant>_passengers.e3d`, w `.mmd` klucz `passengers:` |
| `data/load_weights.txt` | masa sztuki [kg], np. pasażer 80, bagaż 100, `steel_coils` 18500 |

Modelu „złom” nie ma w `412w_v1`; trzeba go poszukać w innych wagonach.

`LoadMinOffset` to najpewniej przesunięcie modelu w dół przy pustym wagonie, po jednej wartości na
ładunek, w kolejności z `LoadAccepted` (ASSUMPTION). Ładunek „rośnie” razem z zapełnieniem.

Propozycja w `.veh`:
```text
load_max 52 t
load wegiel3 model=model/loads/wegiel3.785m empty_offset_m=-1.714
load_rate_t_s 1.0
unload_rate_t_s 0.1
```
Masa ładunku dodaje się do masy pojazdu, więc wpływa na rozruch i hamowanie. Stan załadunku zmienia
komenda i trafia do zapisu gry. Pasażerowie używają tego samego mechanizmu.

## 5. Funkcjonalna kabina bez hard-code

### 5.1 Co daje `.mmd`

```text
main_on_bt: { przycisk-szybki-on mov 0.005 0 0.1 soundinc: ... sounddec: ... }
i-motor_ovld: nadmsiln
brakepress: cyl06 rot 0.73 0 0.1
```
Czyli: funkcja → nazwa submodelu, ruch (`rot` obrót, `mov` przesunięcie), skala, offset, prędkość, dźwięki.
Prefiks `i-` to lampki. `.mmd` nie mówi, co przycisk robi z lokomotywą; tę logikę trzeba opisać u nas.

### 5.2 Model danych

Silnik zna tylko ogólne klocki, a `.veh` je łączy:

| Klocek | Przykład |
|---|---|
| sygnał | `battery.on`, `cylinder.bar`, `engine.rpm` |
| urządzenie | przekaźnik, pompa, sprężarka, przetwornica, pantograf |
| reguła | warunek załączenia i podtrzymania |
| kontrolka | submodel, typ (przełącznik, przycisk, nastawnik), pozycje |
| wskaźnik, lampka | sygnał → ruch lub świecenie |

Szkic:
```text
[device battery]
type    switch

[device fuel_pump]
type    pump
needs   battery.on

[device engine]
type    diesel
start   cab.start_bt & fuel_pump.running & oil.pressure > 0.15
stop    cab.stop_bt | oil.pressure < 0.1

[control battery_sw]
node    wlacznik_baterii
kind    toggle
motion  rot -0.1 0 0.1
drives  battery
sound   on=bat_on.ogg off=bat_off.ogg

[lamp motor_overload]
node    nadmiar
when    motor.overload

[gauge brake_cyl]
node    cyl06
source  cylinder.bar
motion  rot 0.73 0 0.1
```

Zasady:
- Kod nie zna nazw pojazdów ani submodeli, wszystko przychodzi z `.veh`.
- Całe zależności są w jednym `.veh`. Wspólne fragmenty można wciągać przez `include`.
- Nieznany klucz, sygnał lub submodel to błąd z numerem linii.
- Reguły są kompilowane przy wczytaniu; w ticku zero alokacji.
- Każde kliknięcie to komenda (pod multiplayer).
- Nowy rodzaj urządzenia (nie nowy pojazd) nadal wymaga raz dopisać kod.

Importer generuje szkielet: kontrolki i wskaźniki z `.mmd`, domyślne reguły z szablonu rodziny
(spalinowóz, elektrowóz), a nierozpoznane funkcje wypisuje w raporcie.

## 6. Kolejność prac

1. Raport importu i naprawa tekstur.
2. Crash 6Dg.
3. Ładunki na Eaos (mały zakres, widoczny efekt).
4. Kabina SM42 z danych: bateria, pompy, rozruch, nastawnik, hamulce, lampki, wskaźniki.
5. Napęd elektryczny i kabina EP07.
6. EZT i ekrany.

Licencja: modele MaSZyny nie trafiają do repo ani release (decyzja z 2026-12-15).
