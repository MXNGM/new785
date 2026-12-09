# M7: Gracz i kabina ⬜

**Cel:** gracz chodzi po stacji, podchodzi do lokomotywy, wsiada, chodzi po kabinie, siada
i uruchamia SM42 przełącznikami w prostej kabinie z klocków.

## 1. Jolt i chodzenie ⬜
- Jolt Physics (zatwierdzony): FetchContent w `cmake/Dependencies.cmake`, przypięty tag.
  Tylko dla gracza i swobodnych obiektów, **nie dla pociągów**.
- Kontroler postaci: chodzenie po stacji, kolizje z peronami, budynkami i pojazdami
  (kształty z klocków).

## 2. Wsiadanie i ruch w pojeździe ⬜
- Wsiadanie i wysiadanie z lokomotywy (drzwi, stopnie).
- Chodzenie po kabinie w czasie jazdy: gracz w układzie pojazdu.
- Siadanie w fotelu i wstawanie.

## 3. Kamery ⬜
- Z oczu gracza.
- Swobodna (free cam, jak teraz).
- Na lokomotywę (jak teraz pod C).
- Przełączanie klawiszem.

## 4. Kabina SM42: prototyp z klocków ⬜
- Podłoga, ściany, okna, pulpit, fotel, drzwi. Łopatologicznie, jednokolorowe klocki.
- Wymiary z danych SM42 z M4, a gdy ich brak, `ASSUMPTION`.
- **Przełączniki** klikane myszką (raycast, potem komenda) i pod bindami, podpięte do symulacji
  SM42 z M4. Listę bierzemy z prawdziwego pulpitu SM42 (np. bateria, pompa paliwa, rozruch,
  oświetlenie). Po najechaniu widać nazwę.
- Nastawnik i kran hamulca na razie zostają pod bindami.

## Później (po M7, na żądanie właściciela)
Rozbudowa kabiny: pompa oleju, nastawnik i kran w 3D, wskaźniki, kolejne elementy pulpitu.
Docelowo model kabiny od właściciela (`BACKLOG.md`, „Modele 3D”).

## Gotowe, gdy
Dochodzisz z peronu do SM42, wsiadasz, siadasz, klikasz przełączniki i uruchamiasz silnik,
ruszasz, a potem wysiadasz w innym miejscu. Wszystkie trzy kamery działają.
