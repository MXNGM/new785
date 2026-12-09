# Surowe dane OSM (Overpass) dla generatora stacji M5

Dane (c) OpenStreetMap contributors, licencja ODbL. Pobrane 2026-12-09 (~14:05 UTC).

Format: odpowiedź Overpass `[out:json]` (`{"elements": [...]}`), zapisana kompaktowo i spakowana gzip.
Węzły (`out skel`) mają `lat`/`lon`, drogi `nodes` + `tags`, relacje `members` + `tags`.
Czytanie w Pythonie: `json.load(gzip.open(path, "rt", encoding="utf-8"))`.

| Plik | bbox (S, W, N, E) | Elementy | Uwagi |
|---|---|---|---|
| `bedzin.json.gz` | 50.305, 19.095, 50.338, 19.170 | 217 478 | Będzin Miasto + Będzin Ksawera i szlak; w OSM nie ma węzła `railway=station` „Będzin” |
| `dabrowa_gornicza.json.gz` | 50.318, 19.160, 50.343, 19.215 | 172 161 | stacja 50.330374, 19.184823 |
| `wroclaw_glowny.json.gz` | 51.084, 17.015, 51.108, 17.072 | 224 369 | cała wschodnia głowica (pobrane ponownie ~14:40 UTC), stacja 51.097916, 17.037951 |

Zapytanie (bbox podstawiony z tabeli):

```
[out:json][timeout:240][maxsize:536870912];
(
  nwr["railway"](bbox);
  nwr["public_transport"](bbox);
  nwr["building"](bbox);
  way["highway"](bbox);
  nwr["landuse"](bbox);
  nwr["natural"](bbox);
  nwr["waterway"](bbox);
  nwr["leisure"](bbox);
);
out body;
>;
out skel qt;
```

Zawiera też tramwaje (`railway=tram`) i tory nieczynne; generator filtruje sam.
Serwery: overpass-api.de (Będzin, Dąbrowa), maps.mail.ru (Wrocław); private.coffee i kumi.systems
zwracały wtedy błędy bazy.

## Płoty i mury (`*_barriers.json.gz`)

Zapytanie: `[out:json][timeout:180];(way["barrier"~"^(fence|wall|retaining_wall)$"](bbox););out body;>;out skel qt;`
Pobrane 2026-12-09 ~15:19 UTC z overpass-api.de i maps.mail.ru.

| Plik | bbox (S, W, N, E) | Elementy | Drogi |
|---|---|---|---|
| `bedzin_barriers.json.gz` | 50.305, 19.095, 50.338, 19.170 | 21 432 | 4 288 |
| `dabrowa_gornicza_barriers.json.gz` | 50.318, 19.160, 50.343, 19.215 | 19 515 | 4 018 |
| `wroclaw_glowny_barriers.json.gz` | 51.084, 17.015, 51.108, 17.072 | 14 781 | 2 318 |

## Majdan Królewski (linia 71) i Łowicz Przedmieście

Te same dwa zapytania (główne i płoty). Pobrane 2026-12-09 ~15:45 UTC, maps.mail.ru.

| Plik | bbox (S, W, N, E) | Elementy | Uwagi |
|---|---|---|---|
| `majdan_krolewski.json.gz` | 50.34, 21.69, 50.42, 21.80 | 107 082 | stacja Majdan Królewski 50.378961, 21.725229; przystanek M. K. Podlasek 50.362823, 21.736664 |
| `majdan_krolewski_barriers.json.gz` | jw. | 447 | 52 drogi |
| `lowicz_przedmiescie.json.gz` | 52.0811, 19.9347, 52.1051, 19.9587 | 19 047 | stacja 52.093053, 19.946692 (±0.012°) |
| `lowicz_przedmiescie_barriers.json.gz` | jw. | 444 | 52 drogi |
