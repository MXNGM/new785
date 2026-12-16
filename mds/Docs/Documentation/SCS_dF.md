# SCS-1: zdalny pulpit SRK (notatki do integracji)

SCS-1 (ISDR, td2.info.pl, wersja 2021.12.28) to pulpit dyżurnego ruchu dla MaSzyny / TrainDrivera 2:
ustawia przebiegi swoją logiką, a symulatorowi wysyła tylko pojedyncze rozkazy (zwrotnica, semafor)
i dostaje meldunki (zajętość, położenie, sygnał). Plan: zanim powstanie SRK w grze (M10; ten test to M9), gra
obsługuje połączenie TCP z SCS-1, więc da się prowadzić ruch na stacji z prawdziwego pulpitu.

Źródło: https://td2.info.pl/scs/dokumentacja.html (instrukcja użytkownika). Formatu pliku `.scs`
tam nie ma: opis niżej jest wywnioskowany z pulpitów `Głębce.scs` i `Tomaszów Mazowiecki.scs`
(u użytkownika: `C:\Users\hamax\Desktop\resta\scs\`).

## Połączenie
- **Gra = serwer TCP**, SCS-1 = klient. Port domyślny **7424** (127.0.0.1).
- `SCS.exe pulpit.scs -t`: SCS sam próbuje portów 7424..7434 i może wystartować przed serwerem.
  Bez `-t` serwer musi już działać. Po zerwaniu połączenia SCS nie wznawia.
- Tekst ASCII (bez polskich znaków w nazwach), linie zakończone **CR LF** (`#13#10`;
  wariant TD2 `#10#13#0`). Nazwy rozróżniają wielkość liter.
- Start: serwer → `Ready: <nazwa stacji>`; SCS → `GetState`; serwer odsyła stan wszystkich odcinków.
- Na starcie wszystko w stanie zasadniczym: zwrotnice `+`, semafory na Stój.
- Format wiadomości: `<nazwa>:<rozkaz/meldunek>`. Brak keepalive.

## Wiadomości
| Obiekt | SCS → gra (rozkaz) | gra → SCS (meldunek) |
|---|---|---|
| Odcinek izolowany | `X:numer` (pyta o nr pociągu, można ignorować) | `X:w` wolny, `X:z` zajęty, `X:numer=<nr>` |
| Zwrotnica | `X:+`, `X:-` | echo `X:+` / `X:-` po przełożeniu (bez echa → błąd w SCS) |
| Wykolejnica | `X:Zmk`, `X:Otw` | echo |
| Semafor | `X:S1`..`S13`, `Ms1`, `Ms2`, `Os1`, `Os2`, `Sp1`.., `Sz`, `Off` | echo tego samego sygnału |
| Wskaźniki | `W24`, `W19`, `W20`, `W19W20Off`, `W21_<v>`, `W21Off` | bez echa (opcjonalne) |
| Przejazd (SCS steruje) | `<n>_RgL/RgP/SD:otwieraj` / `:zamykaj` | `...:otwarte` / `...:zamkniete` |
| Przejazd (z zewnątrz) | `<n>:utw`, `<n>:zwl` | `<n>:otwarte` / `posredni` / `zamkniete` |
| Licznik osi ssp | — | `<n>_<ct>:ct1` / `ct2` |
| Nieznany obiekt | — | `Unrecognized command <rozkaz>` |

- Meldunek o przełożeniu zwrotnicy, którego SCS nie zlecił, przy zajętym odcinku = rozprucie.
- Przebiegi, blokady liniowe (SBL/PBL) i stany szlaków nie idą przez TCP (logika w SCS).
- Strona gry nie może sama przestawiać obiektów sterowanych z SCS (rozjedzie się stan).

## Plik pulpitu `.scs` (wywnioskowane)
Siatka pulpitu w kratkach; współrzędne `x y` w kratkach.
- `czas HH:MM:SS`
- `ekrany 1 1 0 0 <szer> <wys> 16 1 1 0 0` (Głębce 36×20, Tomaszów 120×60; 16 = px kratki?).
- `odc <nazwa Iz/It> <etykieta|none> x0 y0 x1 y1 x2 y2 x3 y3 <tor stacyjny 0/1> 0 0 <v1→2> <v2→1> 0 0 0 <nr pociągu 0/1>`
  — odcinek: 4 punkty (koniec, punkt kontrolny, punkt kontrolny, koniec). Nazwa = odcinek
  izolowany (`Ge_Iz1`, `Ge_It1`); kilka linii o tej samej nazwie = jeden odcinek.
- `zw <odcinek> <nazwa> <sprzężona|none> none xA yA xS yS x+ y+ x- y- <V+> <V-> <skos> 0 0 0`
  — zwrotnica: ostrze/początek, środek, koniec toru zasadniczego (+), koniec zwrotnego (−).
  `V+ 160, V- 40` = rozjazd; `0 20` = wykolejnica (`Wk…`).
- `sygn <nazwa> x0 y0 x1 y1 x2 y2 <poc> <man> <Sz> <koniec p.> <koniec m.> <typ> <...> <nazwa sąsiada|none> 0`
  — semafor (3 punkty wyznaczają położenie i kierunek), flagi pociągowy/manewrowy/zastępczy.
- `pbl <nazwa> none x y <...> <semafor> none none none none` — półsamoczynna blokada liniowa.
- `obj <typ> x y <tekst|none>` — grafika/opisy; w tekście `_` = spacja, `[c=y]` kolor, `[s=15]` rozmiar.

## Co trzeba w grze, żeby to podpiąć
1. Odcinki izolowane w torze (zakresy na odcinkach toru z nazwą) + liczenie zajętości z pozycji osi.
2. Nazwy zwrotnic zgodne z pulpitem (`Ge_1`, `13`, `Wk13`), przekładanie z czasem i echem.
3. Semafory jako obiekty na torze (nazwa, kierunek, wyświetlany sygnał), na razie bez wpływu na jazdę.
4. Mapa nazw stacja ↔ pulpit (plik obok mapy), serwer TCP w osobnym wątku, rozkazy jako komendy
   symulacji (deterministycznie, jak reszta).
5. Test: atrapa klienta SCS w testach + uruchomienie prawdziwego `SCS.exe <pulpit> -t`.
