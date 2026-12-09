# M8: GUI gry ⬜

**Cel:** proste, ale już ładne UI, które zostaje w grze na stałe.

## 1. Styl ⬜
- Własny motyw Dear ImGui: kolory, font z polskimi znakami, zaokrąglenia, odstępy. Jeden spójny
  wygląd w menu głównym, pauzie i ustawieniach.
- Panel debug zostaje osobno, pod klawiszem, w starym stylu.

## 2. Menu główne ⬜
- Wygląd dla ekranów z M6: Nowa gra, Wczytaj, Kreator świata, Ustawienia, Wyjdź.

## 3. Pauza (Esc) ⬜
- Kontynuuj, Ustawienia, Wyjdź z gry.

## 4. Ustawienia ⬜
- Na start tylko zakładka **Grafika**: preset jakości (niski / średni / wysoki), rozdzielczość,
  pełny ekran albo okno, vsync, limit FPS, zasięg rysowania, gęstość drzew.
- Zapis do pliku ustawień (tekst), wczytywanego na starcie.
- Struktura gotowa na kolejne zakładki (sterowanie i bindy, dźwięk, gra) bez przebudowy.
  Ustawień będzie z czasem dużo.

## Gotowe, gdy
Menu główne, pauza i ustawienia wyglądają spójnie, a ustawienia grafiki działają i zostają
zapisane między uruchomieniami.
