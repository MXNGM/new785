# Roadmapa 785

Gdzie jesteśmy: **wersja 1.0.0** już wyszła. Działa gra z jazdą po stacjach i światach, edytor stacji, generator z prawdziwych map, import pojazdów z MaSzyny, kabina, dźwięk, dym i ładowanie świata w tle. Poniżej to, co robimy dalej, po kolei.

| # | Etap | Co zyskasz |
|---|------|------------|
| 1 | **Generator i mapa z kawałków** | Generator dokończony: zaznaczasz na mapie, które kawałki terenu chcesz, a gra składa z nich stację. Sąsiednie stacje pasują do siebie, budynki mają prawdziwe kształty, a fabryki wyglądają jak fabryki. |
| 1.2 | **Generator: fabryki i inne obiekty** | Generator rozpoznaje fabryki, hale, magazyny, silosy, zbiorniki, kominy, kościoły, szkoły i sklepy z danych OSM i stawia je w odpowiednim stylu, z nowymi modelami. Tereny przemysłowe dostają kontenery, zbiorniki i rury. |
| 2 | **Testowy semafor** | *(miejsce zarezerwowane, opis wkrótce)* |
| 3.0 | **Nowa jazda: malowanie i pociągi bez gracza** *(zrobione)* | Wybór malowania przy stawianiu składu. Można postawić same stojące wagony albo pojedynczą lokomotywę, bez gracza w środku. |
| 3.1 | **Pojazdy z MaSzyny: naprawy i ładunki** | Poprawne tekstury, działający import 6Dg, ładunki na wagonach towarowych, szybszy import. |
| 3.2 | **Pojazdy z MaSzyny: systemy sterowania** | Elektrowozy, składy zespolone i kabina działająca według danych pojazdu, a nie jednego sztywnego wzoru. |
| 3.5 | **Nowa jazda: nowe okno** | Całkiem nowy, ładny ekran stawiania składu w stylu menu: wybór stacji, składu z miniaturami pojazdów i startu. |
| 4.1 | **Zaawansowany edytor** | Skrzyżowania torów, łuki przejściowe, obrotnice, podkład z lotniczego zdjęcia, bramy w płotach. *(po opisie od właściciela)* |
| 4.2 | **Wysokości terenu w edytorze** | Wzgórza i doliny rysowane w edytorze. |
| 5 | **Podstawy misji** | *(miejsce zarezerwowane, czeka na osobny dokument)* |
| 6 | **Dźwięk, światło, dzień i noc, dym** | Wszystkie dźwięki pojazdu z importu, oświetlenie kabiny i przyrządów, zmiana dnia i nocy, bardziej realistyczny dym lokomotyw. |
| 7 | **Wydajność i grafika** | Płynna gra na słabszym sprzęcie dzięki uproszczonym widokom dalekich terenów. Presety jakości od „bardzo niskiej” do „RTX” i wybór wyglądu obrazu. |
| 8 | **Fizyka toru i gracz** | Siły w łukach, przechyłka, wykolejenia, przyczepność, nasypy i przekopy z wysokości terenu. Gracz chodzi po stacji, wsiada, siada w kabinie. |
| 9 | **Launcher** | Mały program, który sam pobiera najnowszą wersję gry i ją uruchamia. |
| 10 | **Sterowanie ruchem: semafory i zajętość** | Ładne semafory, sprawdzanie zajętości torów, odcinki izolowane malowane w edytorze, pulpit SCS-1. |
| 11 | **Dyżurny, urządzenia i multiplayer** | Dyżurny ruchu sterowany przez grę, kolejne generacje urządzeń (mechaniczne, przekaźnikowe, suwakowe), a na końcu gra wieloosobowa. |

## Poza kolejnością
- Błąd: scenariusz bez pociągu wywala grę (do naprawy od razu).

## Kiedyś
Mody z własnymi paczkami modeli i skryptami, dokumentacja formatów, wąski tor 785 i inne rozstawy, silnik graficzny Vulkan.

*Sprzęt: minimum Xeon E5-1650 v1 i GTX 960 2 GB (60 klatek), typowo RTX 2070. Styl: PSX.*
