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
| `zawiercie.json.gz` | 50.476, 19.392, 50.505, 19.452 | 105 887 | pobrał właściciel 2026-12-14 (maps.mail.ru), stacja 50.480637, 19.423162; zapytanie `zawiercie_query.txt`; płoty: 504, brak |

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

Dane: © współtwórcy OpenStreetMap, ODbL 1.0 (openstreetmap.org/copyright). Skąd wziąć nowe: `mds/Docs/Documentation/tools/osm_data/main_dF.md`.
