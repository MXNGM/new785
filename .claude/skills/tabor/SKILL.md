---
name: tabor
description: Research danych technicznych pojazdu kolejowego (lokomotywa, EZT, wagon) do gry 785. Szuka w sieci, zbiera dane ze źródłami i zwraca jeden plik mds/Docs/Documentation/tabor-dane/<pojazd>.md. Używaj, gdy użytkownik wpisze /tabor <pojazd> albo poprosi o znalezienie danych technicznych pojazdu.
argument-hint: <pojazd, np. "Węglarka Eaos" albo "SM42">
---

# Research pojazdu do 785

Pojazd: **$ARGUMENTS** (puste → zapytaj, jaki pojazd, i skończ).

Cel: zebrać jak najwięcej danych potrzebnych do symulacji, każdą ze źródłem. Szukasz sam, nie pytasz
po drodze. Niczego nie zmyślasz: brak danej = wpis w „Nie znaleziono”.

**Jedyny wynik to jeden plik `.md` z danymi.** Nie czytaj i nie zmieniaj kodu, assetów, plików
pojazdów gry, innych dokumentów ani skilli. Nie proponuj zmian w grze.

## 1. Ustal wariant
- Ustal dokładny wariant: seria, typ fabryczny, producent, modernizacje (np. SM42 = Fablok 6D, nie
  6Dg). Rodzina typów (jak Eaos: 401W, 429W, 430Wa) → wybierz jeden typ do gry, napisz który i
  dlaczego, różnice innych typów podaj w nawiasie.

## 2. Szukaj — szybko i na widoku
Rób wszystko sam w tej rozmowie. **Bez agentów w tle** (`general-purpose`, `fork`, `run_in_background`),
bo użytkownik nie widzi wtedy postępu i wygląda to jak zawieszenie.

Narzędzia:
- `WebSearch` — załaduj raz przez ToolSearch (`select:WebSearch`), tryb `standard`. Wysyłaj 3–4
  zapytania naraz w jednej wiadomości.
- Czytanie strony: `WebFetch`, jeśli jest; jeśli nie — wbudowana przeglądarka (`navigate` +
  `get_page_text`) albo agent `web-fetch` na pierwszym planie, z konkretnym pytaniem
  („wypisz liczby: masa, wymiary, … z URL”), nigdy „streść stronę”.
- Strona nie działa / blokuje → nie ponawiaj, bierz następne źródło.
- PDF, z którego `web-fetch` nie wyciągnął tekstu („binarny”, „skan”), ale harness zapisał go
  lokalnie (ścieżka w notce pod raportem agenta) → wyciągnij tekst sam:
  ```
  python -I "<katalog skilla>/scripts/pdftext.py" "<pdf>" "<scratchpad>/<nazwa>.txt"
  ```
  Wynik to tekst w cp1250; polskie litery bywają zgubione („gnówny” = „główny”, „ci  nienie” =
  „ciśnienie”). Potem Grep po „Dane techniczne”, „Parametry”, „MPa”, „obr/min”, „Zbiornik”
  i czytaj tylko znalezione zakresy linii, nie cały plik. Skrypt zwraca 0 → to prawdziwy skan bez
  tekstu, zapisz URL do ręcznego otwarcia. DSU (Dokumentacja Systemu Utrzymania) i DTR
  z przetargów przewoźników (np. jswlogistics.pl) to najlepsze źródła danych, warto ich szukać:
  „<seria> DSU pdf”, „<seria> dokumentacja systemu utrzymania”.

Tempo:
1. Runda 1: 3–4 zapytania ogólne → przeczytaj 2–3 najlepsze strony (zwykle Wikipedia PL + jedna
   strona miłośnicza) → **od razu zapisz plik** (punkt 4) z tym, co jest.
2. Runda 2–3: celowane zapytania na braki (napęd, hamulce, kabina…) → dopisuj do pliku po każdej rundzie.
3. Limit: ok. 15 zapytań i 10 stron. Potem kończ, braki idą do „Nie znaleziono”.
4. Po każdej rundzie jedna linijka dla użytkownika: co znalazłeś, czego jeszcze szukasz.

Kolejność źródeł (od najlepszych):
1. DTR / instrukcja obsługi / katalog producenta lub przewoźnika (PKP Cargo, PKP IC, Koleje Mazowieckie),
   karty katalogowe producentów (Newag, Pesa, Fablok, Gniewczyna, Greenbrier, Tabor Dębica, Pafawag).
2. Przepisy i normy: instrukcje PKP PLK (Ir-1, Ie-1), UIC (np. 544-1 masa hamująca), karty TSI.
3. Wikipedia PL/EN/DE, kolejopedia, encyklopedia MKM (kolej.mkm.szczecin.pl), HTP, transportszynowy.pl,
   mikoleje, kolejowe blogi (np. lokomotywownia), fora (forum.kolej.org.pl, eu07.pl).
4. Symulatory (MaSzyna .fiz, Train Simulator) tylko jako podpowiedź, oznaczone jako niepewne.

Szukaj po polsku i po angielsku/niemiecku, z nazwą serii i typu fabrycznego (np. „SM42 Fablok 6D
dane techniczne”, „SM42 prądnica główna silniki trakcyjne”, „SM42 hamulec masa hamująca”).

Zasady:
- Każda liczba ma źródło (URL). Dwa źródła się różnią → podaj obie wartości.
- Jednostki SI (t, m, mm, kN, kW, bar, l, km/h, s).
- PDF, którego nie da się odczytać → zapisz URL do ręcznego otwarcia.
- Nie kopiuj długich fragmentów tekstu; tylko liczby i krótkie opisy.

## 3. Co zbierać
Bierz to, co pasuje do typu pojazdu (wagon nie ma silnika).

**Ogólne:** producent, lata budowy, liczba sztuk, przewoźnicy, warianty; masa służbowa / własna,
ładowność, masa z ładunkiem; długość ze zderzakami, szerokość, wysokość; układ osi, rozstaw osi
skrajnych / czopów skrętu, rozstaw osi w wózku, średnica kół (nowe/zużyte), nacisk osi, typ wózków,
prędkość maksymalna (próżny/ładowny), minimalny łuk, skrajnia, objętość/powierzchnia ładunkowa.

**Napęd (spalinowy):** silnik (typ, układ, pojemność, moc, obroty jałowe/max, moment, zużycie paliwa),
regulator, zbiornik paliwa, chłodzenie (wentylator, żaluzje, termostaty, temperatury wody/oleju),
rozruch (procedura, bateria).
**Napęd (elektryczny):** napięcie sieci, pantografy, wyłącznik szybki, rozruch (oporowy/impulsowy/
falownik), stopnie nastawnika, bocznikowanie, przetwornica.
**Przekładnia:** prądnica główna (typ, U, I, moc), silniki trakcyjne (typ, liczba, moc, prąd,
obroty), przełożenie, siła pociągowa rozruchowa i ciągła, prędkość ciągła, charakterystyka F(v).

**Hamulce i powietrze:** typ hamulca (Oerlikon, Knorr, ESt), zawór maszynisty (FV4a, …), rozdzielacz,
hamulec dodatkowy, nastawienia G/P/R, próżny/ładowny (przestawiacz, automat ładunkowy), masa hamująca
dla każdego nastawienia, cylindry (liczba, średnica, ciśnienie max), czas napełniania/luzowania,
zbiorniki (ZG, ZP, ZS, pojemności), sprężarka (typ, wydajność), ciśnienia regulatora, hamulec ręczny
(siła lub masa hamująca), hamulec elektrodynamiczny, piasecznice.

**Sprzęgi i zderzaki:** typ sprzęgu, zderzaki (kategoria, skok, energia), luz.

**Kabina i sterowanie:** liczba kabin, pulpit, nastawnik (pozycje), nawrotnik, czuwak, SHP, radio,
sterowanie wielokrotne, oświetlenie, wskaźniki na pulpicie.

**Wygląd (do modelu):** malowania, numeracja, zdjęcia/rysunki referencyjne (tylko URL).

## 4. Zapisz
Nowy plik `mds/Docs/Documentation/tabor-dane/<slug>.md` (małe litery, bez polskich znaków,
np. `eaos.md`, `st44.md`). Folder nie istnieje → utwórz. Plik z wcześniejszego uruchomienia już
istnieje → nie nadpisuj go, dodaj datę do nazwy (`st44-2026-12-09.md`). Format:

```markdown
# <Nazwa> (<typ fabryczny>), dane

<1–2 zdania: jaki wariant bierzemy do gry i dlaczego.> Źródła:
[SKR] https://..., [SKR2] https://... Stan: <dzisiejsza data>.

## Potwierdzone
| Wartość | Dana | Źródło |
|---|---|---|
| ... | ... | SKR, SKR2 |

## Niepewne
| Wartość | Dana | Źródło | Dlaczego niepewne |

## Nie znaleziono (ASSUMPTION)
<lista braków, krótko> + źródła warte ręcznego sprawdzenia (PDF, książki, DTR).
```

Grupuj wiersze tabeli w kolejności z punktu 3. Pusta sekcja „Niepewne” → usuń ją.

## 5. Raport
Krótko po polsku: ścieżka pliku, ile danych potwierdzonych, najważniejsze braki, 1–3 źródła warte
ręcznego otwarcia. Nic więcej nie rób.
