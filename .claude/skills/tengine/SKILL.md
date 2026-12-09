---
name: tengine
description: Zasady pracy nad TEngine / grą "785" — realistycznym symulatorem kolei (C++20, OpenGL z myślą o Vulkanie, fizyka wzdłuż toru, symulacja podzespołów lokomotyw, świat z kafelków-stacji, przyszły multiplayer). Używaj przy KAŻDEJ pracy w tym repozytorium: planowanie, kod, CMake, shadery, fizyka, mapa, review.
---

# TEngine / 785

Symulator kolei: realistyczne lokomotywy, gracz pieszo i w kabinie, świat z kafli-stacji, docelowo multiplayer.
Styl PSX. **Dokumenty są w `docs/`.**

## Start
Czytaj tylko `docs/HANDOFF.md` i `docs/roadmap/NOW.md`. Reszta na żądanie:

| Plik | Kiedy |
|---|---|
| `docs/roadmap/T0.md`–`T10.md` | planowanie, gdy NOW pusty albo zadanie dotyczy etapu |
| `docs/roadmap/Tbd.md`, `CD.md` | gdy coś stamtąd wraca |
| `docs/roadmap/DONE.md` | **nie czytaj**, tylko dopisuj |
| `docs/DECISIONS.md` | przed większą decyzją; dopisz wiersz na końcu |
| `docs/E3D_IMPORT.md` | pojazdy z MaSzyny, `.785m` |
| `docs/SCS.md` | SCS-1 (T8) |
| `references/game.md` | ustalenia o grze, sprzęt, zależności |
| `references/architecture.md` | warstwy, moduły, twarde zasady |
| `references/simulation.md`, `rhi.md`, `cpp.md`, `build.md` | fizyka / renderer / styl C++ / build i zrzuty |

## Roadmapy (`docs/roadmap/`)
- `NOW.md` = priorytet, robisz od góry. Skończone → 1–3 linie do `DONE.md`, usuń z listy.
- **Na koniec każdego zadania (zawsze, także gdy nie chodziło o NOW):** przejrzyj `NOW.md`, `T0`–`T10`, `Tbd.md`, `TbdAudio.md` i `CD.md`; co zrobione, usuń stamtąd i dopisz 1–3 linie do `DONE.md`.
- Czego nie da się zrobić (brak danych, materiałów, testu) → `CD.md` (co, powód, czego trzeba). Nie wlecz.
- `Tbd.md` = kiedyś. `T0`–`T10` = kolejne etapy. `docs/ROADMAP.md` = przegląd dla właściciela, aktualizuj tabelę.
- **Wszystko zwięźle**: punkt = 1–2 linie, bez historii i powtórek.

## Jak pracujemy
1. Po polsku, krótko, telegraficznie. Kod i identyfikatory po angielsku, bez komentarzy.
   Bez wstępów, bez powtarzania pytania, bez podsumowań diffa. Kod/komendy/błędy dokładnie.
2. Kroki po kolei. Duże decyzje (biblioteka, format, architektura) z właścicielem, drobne sam i mówisz.
3. Krok = build bez ostrzeżeń + test albo coś do odpalenia. Na koniec komenda `785.exe`.
4. Edytuj fragmenty (Edit/sed), nie przepisuj plików. Niepotwierdzone wartości = `ASSUMPTION`.
5. Gałąź `dev`: commit i push sam. `main` tylko za zgodą. `MXNGM/785mm` i `I:\MaSZyna` tylko do odczytu.
6. Nowe zależności śmiało proponuj, gdy pomogą (biblioteka zamiast pisania od zera). Przed dodaniem do
   `cmake/Dependencies.cmake` podaj: nazwa, wersja, licencja, rozmiar, po co; właściciel sprawdza i zatwierdza
   (`references/architecture.md`, tabela Zależności).

## Twarde zasady (szczegóły `references/architecture.md`)
- Symulacja (`rail/dyn/sim/world`) nie zna renderera. `gl*` tylko w `rhi_gl/`.
- Stały krok 60 Hz; każda zmiana stanu = komenda (`game/src/commands.hpp`), edycje po pozycjach, nie id.
- Zero alokacji w ticku i klatce. Treść to mody (`assets/mods/`), nic w kodzie nie zna pojazdu/stacji po nazwie.
- Budżet: GTX 960 2 GB (VRAM ≤ 1.5 GB), `/arch:AVX` bez AVX2/FMA, 16.6 ms klatka, tick ≤ 4 ms.

## Przed oddaniem kroku
- [ ] Build Debug/Release bez ostrzeżeń, testy zielone.
- [ ] Zasady wyżej zachowane, budżet GPU.
- [ ] Wszystkie listy (NOW, T0–T10, Tbd, TbdAudio, CD) przejrzane: zrobione usunięte i w DONE; DECISIONS zaktualizowane.
- [ ] Podsumowanie 3–5 linii + komenda do odpalenia.
