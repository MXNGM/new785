# M6: Świat z kafli, menu główne, zapis gry ⬜

**Cel:** świat składa się z kafli-stacji spiętych złączami (z M5). Gracz składa swój świat
w menu, zapisuje go jako plik świata, zaczyna na nim nową grę albo wczytuje zapis.
Pociąg przejeżdża przez złącze jak przez portal: maszynista nie widzi szwu ani ładowania.

## 1. Plik świata ⬜
- Tekstowy, własny format (jak `.stn` i `.veh`): nazwa świata, lista kafli (plik i id),
  połączenia (kafel A, złącze X ↔ kafel B, złącze Y).
- Kafle nie muszą do siebie pasować geograficznie. Połączenie dotyczy tylko złączy.
- Złącza łączą się tylko między kaflami o tym samym rozstawie. Kreator świata nie pozwala na inne.
- Ten sam plik później posłuży serwerowi multiplayer.

## 2. Portal (przejazd przez złącze) ⬜
- Graf torów: spięte złącza sklejają się w jeden graf, a `advance` przechodzi przez złącze
  jak przez zwykły węzeł.
- Każdy kafel ma własny układ współrzędnych. Na złączu jest transformacja (przesunięcie
  i obrót) między kaflami. Sąsiedni kafel jest rysowany za złączem, więc szlak wygląda na ciągły.
- Streaming: sąsiedni kafel ładuje się w tle, gdy pociąg zbliża się do złącza, a daleki jest
  zwalniany. Zero przycięć.
- Niespięte złącze to koniec toru (kozioł, koniec świata).

## 3. Menu główne (działające, wygląd w M8) ⬜
- Menu jest w grze (Dear ImGui), nie w osobnym launcherze. Jedno exe i wspólne UI, a później
  „Połącz z serwerem” w tym samym menu.
- **Nowa gra:** wybór świata, stacji i toru startowego, lokomotywy (SM42) i składu.
- **Wczytaj grę.**
- **Kreator świata:** lista dostępnych kafli, dodawanie ich do świata, spinanie złączy (lista
  albo prosty schemat 2D), walidacja typów (1 tor do 1 toru, 2 do 2), zapis pliku świata.
- **Wyjdź.**

## 4. Zapis gry ⬜
- Plik zapisu: odwołanie do pliku świata i stan symulacji (składy i pojazdy, pozycje na torze,
  prędkości, hamulce, stany podzespołów, zwrotnice, czas gry).
- Wersjonowany. Po wczytaniu symulacja idzie dalej tak samo jak przed zapisem.
- Szybki zapis klawiszem. Zapis z menu pauzy dojdzie w M8 albo później.

## Test
Będzin ↔ Dąbrowa Górnicza spięte w jeden świat. SM42 z węglarkami jedzie w obie strony.

## Gotowe, gdy
Świat Będzin–Dąbrowa Górnicza jest złożony i zapisany w kreatorze, nowa gra startuje
w Będzinie, przejazd do Dąbrowy idzie bez przycięć na GTX 960 (preset niski), a zapis
i wczytanie odtwarzają stan.
