# new-785 / TEngine: plan projektu

Realistyczny symulator kolei wąskotorowej (na start 785 mm): własny silnik w C++20,
renderer OpenGL 4.5 z interfejsem gotowym na Vulkana, fizyka pociągów wzdłuż toru,
symulacja podzespołów lokomotyw, świat składany z kafli-stacji budowanych w grze,
na razie singleplayer, docelowo multiplayer z maszynistami i dyżurnymi ruchu.

Zasady pracy i architektura: `.claude/skills/tengine/` (SKILL.md + references/).
Stan i pułapki: `docs/HANDOFF.md`.

**Mapa dokumentów** (czytaj tylko to, czego potrzebujesz):
- `docs/ROADMAP.md`: ten plik, status i etapy przed nami.
- `docs/roadmap/DONE.md`: archiwum M0–M3. `docs/roadmap/BACKLOG.md`: otwarte rzeczy z M2.
- `docs/DECISIONS.md`: dziennik decyzji (dopisuj tu).
- `docs/SCS.md`: pulpit SCS-1 (tylko przy pracy nad SCS/M7). `docs/vehicles/`: dane pojazdów.

Status etapu: ⬜ nie zaczęty · 🟨 w trakcie · ✅ zrobiony

| Etap | Temat | Status |
|---|---|---|
| M0 | Fundament: okno, pętla 60 Hz, CMake | ✅ |
| M1 | RHI i renderer podstawowy | ✅ |
| M2 | Tory, zwrotnice, edytor torów, stacje `.stn` | ✅ (otwarte rzeczy: `roadmap/BACKLOG.md`) |
| M3 | Dynamika pociągów, hamulec zespolony, lokomotywy | ✅ |
| M4 | Gracz i kabina (Jolt) | ⬜ **następny** |
| M5 | Świat z kafli-stacji | ⬜ |
| M6 | WLs150 „naprawdę” | ⬜ |
| M7 | SRK / SCS-1 | ⬜ |
| M8 | UI gry i dźwięk | ⬜ |
| M9 | Multiplayer | ⬜ |

---

## M4: Gracz i kabina ⬜
- Jolt Physics: kontroler postaci, kolizje ze scenerią i pojazdami.
- Chodzenie, wsiadanie do pojazdu, poruszanie się w pojeździe w ruchu, siadanie
  w fotelu, wysiadanie.
- Kamery: z oczu, swobodna (debug), zewnętrzna.
- Kabina: **klikanie myszką** w elementy 3D (raycast → komenda) oraz **bindy
  klawiszowe** aktywne w kabinie.
**Gotowe, gdy:** da się dojść do lokomotywy, wsiąść, usiąść i ruszyć myszką lub klawiszem.

## M5: Świat z kafli-stacji ⬜
- Pełny format kafla: tory, teren, sceneria, złącza (binarny, chunkowy, wersjonowany).
- Edytor v2: rzeźbienie terenu, stawianie obiektów, definiowanie złączy (punkt styku
  w połowie szlaku).
- Konfiguracja świata: lista kafli i połączeń złączy, transformacja i sklejanie grafu torów.
- Streaming kafli, LOD terenu i scenerii, instancjonowana sceneria, streaming tekstur.
- Dwie testowe stacje połączone szlakiem.
**Gotowe, gdy:** przejazd ze stacji A do B bez przycięć na GTX 960 (preset niski).

## M6: WLs150 (Lyd2) „naprawdę” ⬜
- Framework podzespołów (domeny, wielotaktowość, połączenia jako indeksy).
- Model silnika spalinowego (moment, obroty, temperatura, filtr powietrza…)
  i układu chłodzenia wg dokumentacji.
- Przekładnia mechaniczna: sprzęgło, skrzynia biegów, nawrotnica, przekładnia główna.
- Pneumatyka: sprężarka, zbiornik główny, **hamulec pomocniczy (bezpośredni)**,
  cylindry. WLs150 nie ma hamulca zespolonego. Hamulce ręczne lokomotywy i wagonów.
- Mechanika: resory i zawieszenie, zestawy kołowe.
- Model cieplny i system usterek.
- Kabina WLs150 z działającymi elementami.
**Gotowe, gdy:** lokomotywę da się uruchomić „po kolei” jak prawdziwą, zepsuć złą
jazdą, a hamulec zachowuje się realistycznie.

## M7: SRK: sterowanie ruchem ⬜
- Najpierw (przed własnym SRK): zdalny pulpit **SCS-1** po TCP (gra = serwer, port 7424), notatki
  w `docs/SCS.md`. Wymaga odcinków izolowanych, nazw zwrotnic i semaforów w torze.
- Semafory, tarcze, napędy zwrotnic, przebiegi, zależności, kontrola niezajętości.
- Blokada liniowa między stacjami przez złącza.
- Edytor v3: stawianie SRK i definiowanie przebiegów.
- Pulpit dyżurnego ruchu (UI) działający przez komendy.
**Gotowe, gdy:** jedna osoba ustawia przebiegi, a pociąg jedzie zgodnie z sygnałami między dwiema stacjami.

## M8: UI gry i dźwięk ⬜
- Menu, ustawienia (presety jakości, bindy), wybór świata i pojazdu.
- Dźwięk (miniaudio): silnik, sprężarka, koła na stykach, hamulce, otoczenie.

## M9: Multiplayer ⬜
- Serwer dedykowany, autorytatywny. Komendy klient → serwer, migawki serwer → klient.
- Role: maszynista, dyżurny ruchu.
- Interpolacja i predykcja dla własnego gracza. Konfiguracja świata po stronie serwera.

## Później
- Backend Vulkan.
- Kolejne pojazdy i rozstawy (750, 1000, 1435 mm).
- Wykolejenia, uszkodzenia zderzeniowe.
- Pogoda, pora dnia, warunki przyczepności.
- Mody (pojazdy i kafle z danych, później może skrypty).

---

## Sprzęt i budżety
| | Minimum (preset niski) | Typowy (użytkownika) |
|---|---|---|
| CPU | Xeon E5-1650 v1 (AVX, bez AVX2) | ten sam |
| GPU | GTX 960, 2 GB VRAM | RTX 2070 |
| RAM | 8 GB w systemie, proces ≤ 4 GB | 16 GB |

| Co | Budżet |
|---|---|
| Klatka | 16.6 ms (60 FPS) |
| Tick symulacji (cały świat) | ≤ 4 ms |
| VRAM (preset niski) | ≤ 1.5 GB |
| Draw calle / klatkę | < 2000 na start |
| Alokacje w ticku/klatce | 0 |
| Ładowanie kafla 10×10 km | w tle, bez przycięć |

---

## Pytania otwarte
1. Dane WLs150 (Lyd2): podstawowe dane są (`docs/vehicles/wls150.md`, starczą na M3).
   Brakuje szczegółów silnika, skrzyni biegów, pneumatyki i zdjęć kabiny (na M6).
2. Jaki rodzaj blokady liniowej i SRK na pierwszych stacjach (np. ręczne
   zwrotnice + telefoniczne zapowiadanie, czy semafory kształtowe)? Potrzebne w M7.
3. Wagony na start: jakie typy (węglarki, wagony osobowe…)? Potrzebne w M3.
