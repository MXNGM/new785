# Później i kiedyś

Rzeczy poza etapami M4–M10. Bierz je tylko, gdy właściciel o nie poprosi.

## Później (zaplanowane, bez kolejności)
- **Dźwięk** (miniaudio, zależność do zatwierdzenia): silnik, sprężarka, koła na stykach,
  hamulce, otoczenie.
- **Multiplayer:** autorytatywny serwer dedykowany, komendy od klienta do serwera i migawki
  od serwera do klienta, interpolacja i predykcja, role maszynisty i dyżurnego. Serwer używa
  pliku świata z M6, a w menu dochodzi „Połącz z serwerem”.
- **Modele 3D:** właściciel da modele lokomotyw i drzew (w trakcie albo pod koniec). Podmieniamy
  wtedy klocki SM42 i węglarki, kabinę i drzewo bazowe. Import glTF już jest.
- **Wąski tor (785 mm), powrót:** odblokować wczytywanie 785, potem WLs150 (Lyd2) i Lxd2
  „naprawdę” na frameworku z M4: silnik, przekładnia mechaniczna (sprzęgło, skrzynia biegów,
  nawrotnica, przekładnia główna), hamulec pomocniczy bezpośredni (WLs150 nie ma zespolonego),
  hamulce ręczne, resory, model cieplny, usterki, kabina WLs150. Brakujące dane:
  `docs/vehicles/wls150.md`.
- **Inne rozstawy:** 600, 750, 1000, 1520 i kolejne.
- **Obrotnice** (na schematach kółko z kreską): tor obrotowy jako obiekt. Import OSM przerywa
  dziś tor w tym miejscu.
- Kolejne pojazdy 1435.
- Backend Vulkan.
- Wykolejenia, uszkodzenia zderzeniowe.
- Pogoda, pora dnia, warunki przyczepności.
- Mody (pojazdy i kafle z danych, później może skrypty).

## Kiedyś (pomysły bez terminu)
Nie robić, dopóki właściciel nie uzna, że to czas.
- **Mapa wysokości:** teren z NMT (GUGiK, da się pobrać wycinek w zadanej rozdzielczości)
  albo z innego źródła. Tor wygładzony (małe pochylenia), teren docięty do toru nasypami
  i przekopami. Do tego czasu generator robi płaski teren.
