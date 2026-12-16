

# Chunkowy System Mapy
- Mapa składa sie z minimum 1 chunka.
- Mamy małe chunki i duze chunki,
- Mały chunk - 500x500 (m)
- Duży chunk - 2000x2000 (m)

# Struktura foldera
- Przykład Lisków (stacja 1km (x) na 3km (y)):
    ```text
    Lisków.785.stcc
    ├── station.cl
    ├── lisków.stn2
    ├── sector.sncl
    │   ├── sec_0x0.785.sec
    │   │   ├── c_0x0.785.chunk
    │   │   ├── c_1x0.785.chunk
    │   │   ├── c_0x1.785.chunk
    │   │   ├── c_1x1.785.chunk
    │   │   ├── c_0x2.785.chunk
    │   │   ├── c_1x2.785.chunk
    │   │   ├── c_0x3.785.chunk
    │   │   └── c_1x3.785.chunk
    │   └── sec_0x1.785.sec
    │       ├── c_0x0.785.chunk
    │       ├── c_1x0.785.chunk
    │       ├── c_0x1.785.chunk
    │       └── c_1x1.785.chunk
    └── prerender
        ├── sec_0x0.785.ldl
        │   ├── LOD.lds
        │   ├── c_0x0.785.ldc
        │   ├── c_1x0.785.ldc
        │   ├── c_0x1.785.ldc
        │   ├── c_1x1.785.ldc
        │   ├── c_0x2.785.ldc
        │   ├── c_1x2.785.ldc
        │   ├── c_0x3.785.ldc
        │   └── c_1x3.785.ldc
        └── sec_0x1.785.ldl
            ├── LOD.lds
            ├── c_0x0.785.ldc
            ├── c_1x0.785.ldc
            ├── c_0x1.785.ldc
            └── c_1x1.785.ldc
    ```
## rozszerzenia:
- ### .cl
    - ChunkList. Lista jak polaczyc chunki
    - Jest to tez lista jakby wszystkich chunków 

- ### .sec
    - Sector. Zip mający wszystkie chuncki w danym sektorze (sektor to 2km x 2km).
    - Jest to zwykly zip, i gra rozpakowywuje do tempa to podczas funkcjonowania.

- ### .chunk
    - Zawiera dane dla chunka danego.
    - chunk jest 0.5km na 0.5km
    - Nazwyanie:
        - c_{x}x{y}.785.chunk
        - x - pozycja x na sektorze 
        - y - pozucja y na sektorze

- ### .sncl
    - sectorAndChunkList - ma nieskompresowane dane, to lista sektorów i chunków jakie ma w sobie, a jak sie rozpakuje to ma w sobie chunki i sektory

- ### .ldc
    - LowDetailChunk - Jest to specjalny prerendec chunka, ze w grze powyzej ilostam pokazuje to zamiast całego chunka wyliczać zeby wiesz optymalizacja.

- ### .lds
    -LowDetailSector - jest to prerender całego sektora barzo uproszczonego, W teorii lds to nie jest osobny plik tylko ldl mozna wczytać jako lds, albo rozpakować i dostaniemy ldc.

- ### .ldl
    - LowDetailLibrary. Jest to tez zip 

- ### .stcc
    - Paczka stacji. Posiada ona 

- ### .stn2
    - to co wczytuje gra. 

## Reguły:
- ### Generowanie:
    - Teraz zaznaczyć sie da na mapie takimi kwadracikami, które chce sie wyrenderować które nie.
    - Generator sam dzieli na sektory. jest to grupa 16 chunków. 
    - jezeli chunk nie jest generowany, nie musi nawet powstawać plik .chunk

- ### Edytor:
    - Przy opuszczeniu edytora, kazdy chunk dostaje prerender do ldc

- ### Renderowanie:
    - #### Odległości
        - 50km w góre, nic nie jest nawet wczytywany
        - 40 - 38 km - czas na wczytanie lds
        - 38 - 15 km - Wczytany lds z ldc. cały sektor jest LOD
        - 25 - 23 km - czas na wczytanie ldc.
        - 23 - 5 km - ldc
        - 5 - 3 km - czas na zmiane z ldc na pełny render
        - 3 - 0 km - pełny chunk ładny
