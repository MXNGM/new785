# Gra, sprzęt, zależności

## Sprzęt i budżety

- Minimum (preset „niski”, MUSI działać): **Xeon E5-1650 v1** — AVX, **bez AVX2/FMA/F16C**,
  kompilujemy z `/arch:AVX`, bez intrinsics AVX2/FMA. **GTX 960 2 GB**: VRAM ≤ 1.5 GB,
  tekstury BC, streaming mipów. RAM procesu ≤ 4 GB.
- Typowy (użytkownik): RTX 2070, 16 GB RAM.
- Klatka 16.6 ms; tick symulacji całego świata ≤ 4 ms na jednym rdzeniu.
- Grafika lekka: low-poly, BC1, wierzchołek 20 B. Pojazdy: modele `.785m` (import E3D), klocki gdy brak modelu.
- **Styl graficzny: PSX** (wygląd gier z PlayStation 1, decyzja właściciela): mało wielokątów, tekstury
  ≤ 128 px (trawa 64 px), proste kolory, bez bloom/SSAO. Nowe modele i tekstury robimy w tym stylu.

## Ustalenia o grze

- Rozstaw to parametr toru i pojazdu, nigdy stała (785 mm i 1435 mm już działają).
- Lokomotywy: Lxd2, WLs150 (sztywna rama, tylko hamulec dodatkowy), SM42 (1435).
- Kabina: myszka (klikanie w 3D) + bindy. UI: Dear ImGui.
- **Treść to mody, nie kod** (`assets/mods/`, opis w `te/world/mods.hpp`): `mods/vehicles/` (`.veh`),
  `mods/stations/` (`.stn`), `mods/tracks/` (prefaby rozjazdów, `user.txt` = własne gracza),
  `mods/consists/`. Gra szuka w podfolderach do 5 poziomów. Nic w kodzie nie zna pojazdu,
  stacji ani rozjazdu po nazwie; komendy niosą geometrię (np. R i kąt rozjazdu), nie indeksy list.
- Tor można edytować w grze (edytor wbudowany, narzędzia 1–9, widok 2D F2, wymiary, ukresy).
- Sterowanie ruchem docelowo przez SCS-1 po TCP (port 7424), patrz `docs/SCS.md`.
  Generatora pulpitów SCS nie robimy.

