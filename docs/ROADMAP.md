# new-785 / TEngine: plan projektu

Realistyczny symulator kolei wąskotorowej (na start 785 mm): własny silnik w C++20,
renderer OpenGL 4.5 z interfejsem gotowym na Vulkana, fizyka pociągów wzdłuż toru,
symulacja podzespołów lokomotyw, świat składany z kafli-stacji budowanych w grze,
na razie singleplayer, docelowo multiplayer z maszynistami i dyżurnymi ruchu.

Zasady pracy i architektura: `.claude/skills/tengine/` (SKILL.md + references/).

Status etapu: ⬜ nie zaczęty · 🟨 w trakcie · ✅ zrobiony

---

## M0: Fundament ✅ (2026-12-09)
Cel: puste okno z pętlą gry, które się buduje jednym poleceniem.
- CMake + `CMakePresets.json` (debug / release / profile / asan), opcje MSVC (`/arch:AVX`).
- Zależności przez FetchContent: GLFW, glad2, GLM, Dear ImGui, Tracy, doctest.
- `core/`: log, asercje, `Handle<T>`, arena per klatka, zegar.
- `platform/`: okno, input (klawiatura, mysz), mapowanie inputu na akcje (bindy).
- Pętla gry: **stały krok 60 Hz** + render z interpolacją, licznik FPS/TPS w ImGui.
- Kolejka komend (szkielet) i pierwszy test jednostkowy.
**Gotowe, gdy:** okno z nakładką ImGui pokazuje stabilne 60 TPS, a Tracy widzi tick i klatkę.

## M1: RHI i renderer podstawowy ⬜
- Interfejs `te::rhi` + backend GL 4.5 (DSA, debug output, fence'y, liczenie VRAM).
- Reversed-Z, depth 0..1, render względem kamery.
- Kamera swobodna (fly), siatka podłogi, debug draw (linie).
- Ładowanie glTF (cgltf), tekstury z kompresją BC, proste światło słoneczne.
- Instancing i frustum culling. Presety jakości (szkielet).
- Shadery GLSL 450 w stylu kompatybilnym z SPIR-V, hot reload.
**Gotowe, gdy:** scena z kilkuset tysiącami instancji (np. podkładów) trzyma 60 FPS
i mieści się w 1.5 GB VRAM.

## M2: Tory + edytor torów ⬜
- Splajn z parametryzacją po długości, profil pionowy, przechyłka, rozstaw (785 mm).
- Graf torów, zwrotnice (stan zmieniany komendą), `advance(pos, ds)`.
- Generowanie geometrii: szyny jako siatka wzdłuż splajnu, podkłady instancjonowane.
- **Tryb edytora w grze (v1)**: kładzenie i edycja torów, wstawianie zwrotnic,
  undo/redo przez komendy edytora.
- Zapis i odczyt (pierwsza wersja binarnego formatu kafla, tylko sekcja torów).
- Testy jednostkowe geometrii i przechodzenia przez zwrotnice.
**Gotowe, gdy:** da się w grze ułożyć pętlę z mijanką, zapisać, wczytać, a po torach
jeździ debugowy „punkt”.

## M3: Dynamika pociągów, podstawy ⬜
- Definicja pojazdu (plik danych): masa, długość, wózki/osie, zderzaki, sprzęg, model 3D.
- Prowadzenie po torze dwóch typów: **wózki** oraz **sztywna rama z osiami**
  (WLs150 ma układ C, bez wózków) → pozycja i orientacja pudła.
- Siły: uproszczona trakcja, uproszczony hamulec, opory ruchu, pochylenie, łuk, przyczepność.
- Skład: sprzęgi i zderzaki sprężysto-tłumiące (test stabilności integratora).
- Kolizje między składami, pchanie, dobijanie, sprzęganie i rozprzęganie (komendami).
- Komendy: nastawnik, hamulec, kierunek, sprzęgnij/rozprzęgnij, zwrotnica.
**Gotowe, gdy:** WLs150 (na razie bryła i uproszczony model) wozi kilka wagonów,
pcha inny skład, a 20 pociągów po 30 wagonów mieści się w budżecie ticku.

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

---

## Dziennik decyzji
| Data | Decyzja | Powód |
|---|---|---|
| 2026-12-09 | C++20, MSVC (VS 2022), CMake + presety, FetchContent | narzędzia użytkownika, prosty build |
| 2026-12-09 | OpenGL 4.5 DSA za interfejsem RHI w stylu Vulkana | szybki start, łatwy port na Vulkan |
| 2026-12-09 | Pociągi fizyczne wzdłuż splajnu toru (1D), nie jako bryły 3D | realizm, stabilność, wydajność, determinizm |
| 2026-12-09 | Stały krok 60 Hz, podsystemy wielotaktowe | wydajność, pod multiplayer |
| 2026-12-09 | Wszystkie zmiany stanu przez komendy | multiplayer, replay, testy, undo w edytorze |
| 2026-12-09 | Pozycje świata w double, render względem kamery, reversed-Z | kafle do 10×10 km |
| 2026-12-09 | Świat z kafli-stacji ze złączami w połowie szlaku | modularne mapy w stylu TD2 |
| 2026-12-09 | Jolt tylko dla gracza i swobodnych obiektów | pociągi mają własną fizykę |
| 2026-12-09 | Kompilacja pod AVX (bez AVX2/FMA) | Xeon E5-1650 v1 |
| 2026-12-09 | Minimum GPU: GTX 960 2 GB, VRAM ≤ 1.5 GB, tekstury BC, presety | szeroka dostępność |
| 2026-12-09 | Rozstaw 785 mm na start, rozstaw jako parametr | decyzja użytkownika |
| 2026-12-09 | Pierwsza lokomotywa: WLs150 (Lyd2) | decyzja użytkownika |
| 2026-12-09 | Rola dyżurnego ruchu w MP, SRK w kaflu stacji | decyzja użytkownika |
| 2026-12-09 | Kabina: myszka na elementy 3D + bindy klawiszowe | decyzja użytkownika |
| 2026-12-09 | Edytor stacji wbudowany w grę, format kafla binarny i wersjonowany | decyzja użytkownika, szybkie ładowanie |
| 2026-12-09 | UI: Dear ImGui ze stylem gry (edytor, menu), własny HUD później | prostota, jedno UI do edytora i gry |
| 2026-12-09 | Wersje: GLFW 3.4, GLM 1.0.3, ImGui v1.93.1-docking, Tracy v0.15.0, doctest 2.4.12; glad2 (GL 4.6 core) wygenerowany do `third_party/glad` | przypięte tagi, build bez Pythona |
| 2026-12-09 | Generator CMake: Visual Studio 17 2022 (multi-config) | działa bez środowiska vcvars |
| 2026-12-09 | Repo: `new-785` (nazwa robocza), stare `MXNGM/785mm` nietknięte | decyzja użytkownika |
