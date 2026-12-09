# Surowe dane OSM (Overpass) dla generatora stacji M5

Dane (c) OpenStreetMap contributors, licencja ODbL. Pobrane 2026-12-09 (~14:05 UTC).

Format: odpowiedź Overpass `[out:json]` (`{"elements": [...]}`), zapisana kompaktowo i spakowana gzip.
Węzły (`out skel`) mają `lat`/`lon`, drogi `nodes` + `tags`, relacje `members` + `tags`.
Czytanie w Pythonie: `json.load(gzip.open(path, "rt", encoding="utf-8"))`.

| Plik | bbox (S, W, N, E) | Elementy | Uwagi |
|---|---|---|---|
| `bedzin.json.gz` | 50.305, 19.095, 50.338, 19.170 | 217 478 | Będzin Miasto + Będzin Ksawera i szlak; w OSM nie ma węzła `railway=station` „Będzin” |
| `dabrowa_gornicza.json.gz` | 50.318, 19.160, 50.343, 19.215 | 172 161 | stacja 50.330374, 19.184823 |
| `wroclaw_glowny.json.gz` | 51.090, 17.020, 51.106, 17.058 | 114 287 | część pasażerska, stacja 51.097916, 17.037951 |
| `wroclaw_glowny_wide.json.gz` | 51.084, 17.015, 51.108, 17.072 | 224 369 | szerszy obszar Wrocławia Gł. dla scenerii (pobrane 14:37 UTC, overpass-api.de) |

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
