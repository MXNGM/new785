# NOW: priorytet teraz

Kolejka od góry. Zrobione → skrót do `DONE.md`, usuń stąd. Nie da się → `CD.md`.

1. **Trawa daleko bez granicy widoczności:** na dużym polu widać, gdzie kończy się trawa (zasięg rysowania). Dalej uproszczenie: impostor / płaty z teksturą trawy albo pas przejścia, żeby pole wyglądało ciągle aż do horyzontu.
2. **Generator: granice sąsiednich stacji na mapie:** przy dogenerowaniu stacji do świata (np. Ząbkowice do Zagłębia) pokazać obszary (`assets/osm/*.geojson`) i tory innych stacji; punkty wielokąta przyciągają się do granicy sąsiada, żeby kafle pasowały bez ręcznego dopasowania.
3. **Szybszy import E3D:** pomiar, gdzie idzie czas (parsowanie, tekstury DDS, kompresja PS1 w Pythonie); wiele wątków (tekstury, warianty, człony EZT równolegle); kompresja PS1 przepisana z Pythona na C++, jeśli to ona spowalnia.
