# Changelog 785 - wersja 1.0.2

## v1.0.2 (2026-12-18)

- **Nowa jazda przebudowana:** trzy kroki (Dokąd / Czym / Jak), kafelki pojazdów z sylwetkami, malowanie per pojazd, kilka składów, animacje, skalowanie od 1280x720 do 4K.
- **Szybszy import E3D:** kompresja PS1 w C++ zamiast Pythona i praca na wszystkich rdzeniach. SM42: z 44 s do ok. 5 s, EZT 430wa: z 44 s do ok. 3 s.
- **Generator stacji, klasy budynków:** typy budynków (kościół, szkoła, przemysł, magazyn, sklep, biuro, blok, kamienica, dom, garaż, stodoła) z pliku `assets/mods/buildings/classes.txt`: domyślna wysokość i dach płaski.
- **Generator stacji, obiekty z OSM:** kominy, silosy, zbiorniki, wieże ciśnień, maszty, żurawie, słupy i wieże energetyczne, transformatory, latarnie jako modele, kontenery i zbiorniki na terenach przemysłowych. Silosy, zbiorniki i kominy nie są już wyciągane jako budynki z oknami.
- **Nowe modele** w paczkach `ps2_buildings`, `ps2_industry`, `ps2_rail` (w stylu PS2).
- Wycofany system komponentów (silniki, prądnice, skrzynie); komunikat o banie IP przy pobieraniu OSM; paski złącza na otwartych końcach ukryte w świecie.
