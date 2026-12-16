# Edytor komponentów (2026-12-16)

Wejście: menu główne, Narzędzia, "Edytor komponentów" (albo `785.exe --component-editor "<nazwa>"`). Lewa kolumna: zakładki Silniki / Prądnice / Skrzynie, wyszukiwarka, Nowy, Duplikuj, Usuń (z potwierdzeniem). Środek: formularz z grupami zwijanymi, suwak + pole liczbowe z jednostką, tooltip na etykiecie, zakres i błąd przy polu, żółty znaczek `[szacunek]` (komentarz `ASSUMPTION` w pliku) albo `[brak danych]` (klucza nie ma), przycisk Potwierdź (usuwa komentarz) / Wpisz domyślną. Prawa kolumna: wykresy `ImDrawList` (silnik: moc i moment od obrotów; prądnica: narastanie i opadanie wzbudzenia, siła od prędkości). Dół: Zapisz, Zapisz jako. Zapis sprawdza parserem (błąd z numerem linii), zachowuje komentarze i nieznane klucze, po zapisie gra przeładowuje listy komponentów.

Schemat pól: tablice `engineFields()` i `generatorFields()` w `component_editor.cpp` (klucz, grupa, etykieta, jednostka, min, max, domyślna, opis). Nowy rodzaj komponentu = nowa tablica.

Nie ma jeszcze: odsłuchu paczki dźwięków, przycisku "Testuj w Lokomotywowni", eksportu/importu paczki, osobnej plakietki "wbudowany/mod".
