# Changelog 785

Przy każdym większym release dopisujemy tu wpis (i na stronę 785). Statystyki FPS i czasy wczytywania zapisujemy z tego samego testu.

## v0.3.0-alpha (w przygotowaniu)

![Świat z góry](docs/img/changelog/swiat-z-gory-1.webp)
![Węzeł Łazy z góry](docs/img/changelog/swiat-z-gory-2.webp)
![Kabina SM42](docs/img/changelog/kabina-sm42.webp)

- Po optymalizacjach i zrobieniu światów, przy zasięgu drzew 4 km, węzeł Łazy renderuje się w 60 FPS. Wczytywanie gigantycznych map nie trwa wieczność.
- Zasięg widzenia: jak ma się coś więcej niż kalkulator, może być praktycznie nieskończony. Mapa jest pocięta na kawałki 1×1 km, a dalekie kawałki mają uproszczone wersje (LOD), więc widać całą okolicę naraz i są ładne widoki na górskich liniach.
- Wczytywanie w tle za ekranem ładowania; tory, sceneria i drzewa liczone na kilku wątkach i wysyłane na kartę po kawałku.
- Dalekie atrapy do 8 km: ziemia, budynki, lasy, tor. Koniec świata nie jest widoczny.
- Suwak „Zasięg drzew” w ustawieniach (gdzie drzewa zamieniają się w zielony blok lasu).
- Generator stacji sam pobiera dane OSM, wyjazdy jako punkty na mapie, perony zapisane w OSM jako relacje (np. Zawiercie, peron 1/2).
- Menu „Narzędzia”: edytor i generator stacji, kreator światów, import pojazdu E3D.

### Statystyki (RTX 2060, 1280×720 i 1920×1080, Ultra)

| Test | Przed | Po |
|---|---|---|
| Wczytanie „Testowego Świata” (4 kafle, 828 km torów) | ok. 13 s + kilka minut przy zmianie kamery | ok. 3 s do gry, kawałki w tle |
| Pierwsza klatka po wczytaniu | ok. 5 s | ok. 1 s |
| Parser plików `.stn` (15 MB) | ok. 3,8 s | ok. 0,65 s |
| Drzewa stref całego świata | 149 s (17,7 mln drzew) | liczone na kawałek, 0–0,5 s w tle |
| Perony całego świata | 2,7 s | 0,1 s |
| Lot kamerą 300 m/s | zacięcia kilka sekund | 17–18 ms na klatkę, pojedyncze do ok. 30 ms |
| Węzeł Łazy z góry, drzewa do 4 km (1920×1080) | – | 55–60 FPS |

## v0.2.0-alpha

- Narzędzia w paczce (Python, texcook, stationgen), menu „Narzędzia”, import E3D w stylu gry.

## v0.1.1-alpha, v0.1.0-alpha

- Pierwsze wydania: jazda SM42 po stacjach z OSM, edytor, generator, zapis gry.
