# roadmapRaw (szkic) — techniczna, kolejność wykonania

Źródło: NOW, T0-T10, Tbd, TbdAudio, CD, other/suggestion.md, other/suggestion2.md, uwagi właściciela 2026-12-16. Szczegóły w S#.md. Kolejność może się zmienić (właściciel).

| S | Temat | Zależy od | Status |
|---|---|---|---|
| S1 | Generator + chunki 512/2048 (bez LOD), format `.stn2`, konwerter stacji | miniz (zgoda) | do zrobienia |
| S1.2 | Generator: rozpoznawanie fabryk i innych obiektów OSM + nowe paczki modeli (PSXBuildings, Industrial, Buildings, FreeIndustrialAssets) | S1 (bez zmian chunków) | **zlecone teraz** |
| S2 | TESTOWY SEMAFOR | ? | zarezerwowane, brak opisu |
| S3.1 | Import: naprawy tekstur, 6Dg, ładunki, **szybszy import (kilka sekund, zlecone teraz)** | - | pkt 4 zlecony |
| S3.2 | Import: kabina z danych, elektryczne, EZT, ekrany | S3.1 | do zrobienia |
| S3.5 | Nowa jazda: totalna przebudowa GUI (ładny plakatowy styl, trzy kroki, miniatury) | - | **zlecone teraz** |
| S4.1 | Zaawansowany edytor | **md od właściciela (BLOKADA)**, S1 | zarezerwowane |
| S4.2 | Wysokości terenu w edytorze | S4.1, S1 | zarezerwowane |
| S5 | Podstawa pod misje | dokument md od właściciela (WYMAGANY) | zarezerwowane |
| S6 | Dźwięk, światło kabiny, dzień/noc, realistyczny dym | S3.2 | do zrobienia |
| S7 | Wydajność: LOD (ldc/lds/ldl) + presety grafiki | S1, S4.2 | do zrobienia |
| S8 | Fizyka toru + gracz + NMT | S4.2, S7 | do zrobienia |
| S9 | Launcher z aktualizacją | S1 (miniz) | do zrobienia |
| S10 | SRK: semafory, zajętość, odc. izolowane, SCS-1 | S2, S4.1 | do zrobienia |
| S11 | AI dyżurny, mech/przekaźn./suwakowe, multiplayer | S10 | pod jednym S#, do rozbicia |

## Decyzje właściciela 2026-12-16
- Chunk 512×512 m, sektor 2048×2048 m (4×4). Chunki łączą się geograficznie.
- `.stn2` = nowy format; stacje do konwersji.
- LOD: 0-1,5 km pełny, 1,5-5 km ldc, 5-15 km lds, histereza (wczytaj <1,5, zwolnij >1,8); jeden manifest `.stn2`; lds osobny plik; zip czytany do pamięci (miniz); `.stcc` płaski; edytor przelicza LOD tylko dla zmienionych.
- S4.1 i S4.2 wymagają md od właściciela przed pracą.
- Release **v1.0.0** wykonany 2026-12-16 (prerelease na GitHubie).

## Poza etapami
- (BUG `.scn` bez składu naprawiony 2026-12-16, zob. DONE_dF.)
- Zablokowane przez właściciela/dane (zostają w swoich S#, oznaczone BLOKADA): pomiar 60 FPS na GTX 960 (S7), DTR SM42 (S3.2), plik dźwięku `fuelpump` SM42/ST44 (S6), odsłuch głośności (S6), licencje paczek (S1).

## Kiedyś (nie w etapach)
Wymienne komponenty pojazdów (silnik, prądnica, skrzynia, silniki trakcyjne, pneumatyka z suwakami), edytor komponentów i przebudowa okna Nowa jazda: **wycofane z gry 2026-12-18 decyzją właściciela**, plany zaparkowane w `Plan/Parked/` (S3.3, S3.4, S3.5, ImportBetterPlan), dane silników w `Docs/Documentation/engines/`. Do ponownego zaplanowania. Do tego czasu parametry i dźwięki pojazdu importują się z MaSzyny jak dawniej.
Parowozy (rdzeń parowy: kocioł, para, tender; kiedy właściciel przypomni); mody etap 2 (paczki modeli) i 3 (skrypty); `docs/dokumentacja/*.md` formaty; wąski tor 785 (WLs150, Lxd2), inne rozstawy, ukresy ≠1435; Vulkan; drzwi pasażerskie i mostki (po EZT/wagonach osobowych i peronach z pasażerami); pogoda (deszcz/burza ambient).

## Otwarte
1. SCS-1 wpisany do S10 (ASSUMPTION).
2. HANDOFF.md ma dużo historii; po restrukturyzacji rozbić na handoff dev/plan + moduły.
3. `assembleWorld`/kreator światów pod siatkę geograficzną (S1): zakres do ustalenia przy S1.
