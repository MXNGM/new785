# C++ w TEngine: styl, wydajność, narzędzia

Na podstawie ogólnych wskazówek „cpp-pro” (modern C++, pamięć i wydajność, build i tooling),
dostrojonych pod silnik gry czasu rzeczywistego. Tam, gdzie ogólna rada koliduje z grą
(np. „preferuj shared_ptr”, „wyjątki wszędzie”), obowiązuje ten plik.

## Nowoczesny C++, którego używamy

- **concepts** do ograniczania szablonów (np. `template<Component T>`) zamiast SFINAE.
- **designated initializers** do opisów zasobów:
  `rhi::BufferDesc{ .size = 4096, .usage = rhi::BufferUsage::Uniform }`.
- **`constexpr`** dla stałych fizycznych i tablic przeliczeniowych.
- **`std::span`** jako parametr zamiast `const std::vector&` + rozmiar.
- **`enum class`** z jawnym typem bazowym (`enum class Gear : uint8_t`).
- **`<=>`** = default dla prostych struktur porównywanych.
- `std::format` tylko poza gorącą ścieżką (logi, UI debug).

Ostrożnie lub wcale:
- **Coroutines**: nie w silniku na razie. Do ewentualnego ładowania assetów później.
- **Modules C++20**: NIE. Wsparcie w MSVC/CMake i narzędziach wciąż bywa kapryśne,
  zostajemy przy nagłówkach + `#pragma once`.
- **Ranges/views**: OK w kodzie narzędzi i inicjalizacji. W gorącej ścieżce zwykła pętla
  (przewidywalny kod w Debug, szybkie buildy Debug).
- **`std::function`** w gorących ścieżkach: nie (alokacja, pośredniość).
- **RTTI / `dynamic_cast`**: nie w silniku.

## Pamięć

- Własność: wartość > `std::unique_ptr` > (wyjątkowo) `std::shared_ptr`.
- Brak gołego `new`/`delete` poza alokatorami i wrapperami RAII.
- Zasoby silnika przez `Handle<T>` (32 bit: 20 bit indeks + 12 bit generacja) i pule.
  Uchwyt da się bezpiecznie trzymać, serializować i wysłać po sieci; wskaźnik nie.
- **Alokatory**:
  - `FrameArena`: bump allocator czyszczony co klatkę (dane tymczasowe renderu).
  - `TickArena`: to samo dla ticku symulacji.
  - Pule obiektów o stałym rozmiarze dla rzeczy tworzonych i niszczonych w trakcie gry.
- Kontenery w gorącej ścieżce mają `reserve()` przy inicjalizacji. Tracy z
  `TracyAlloc` / `TracyFree` pokazuje, czy coś alokuje w ticku.
- RVO/NRVO: zwracaj przez wartość, nie przez parametr wyjściowy, chyba że to bufor
  wielokrotnego użytku.

## Układ danych (data-oriented)

- Rzeczy iterowane co tick (pojazdy, osie, wózki, sprzęgi, elementy obwodów)
  trzymamy w ciągłych tablicach. Gdzie pętla dotyka tylko części pól, rozważ **SoA**.
- Gorące i zimne dane oddzielnie: np. `VehicleDynamics` (s, v, a, siły) osobno od
  `VehicleInfo` (nazwa, ścieżka modelu, numer).
- Unikaj wirtualnych wywołań per element per tick. Polimorfizm podzespołów robimy przez
  osobne tablice per typ (wszystkie silniki trakcyjne w jednej tablicy, wszystkie
  zbiorniki powietrza w drugiej) i aktualizujemy je tablica po tablicy.
- `alignas(64)` dla danych zapisywanych z wielu wątków (false sharing).

## SIMD

- Target: **AVX (bez AVX2/FMA)**, czyli 8 floatów lub 4 double na raz, bez fused multiply-add.
- Najpierw pozwól kompilatorowi wektoryzować (proste pętle po SoA, `/arch:AVX`,
  `/Qvec-report:2` do sprawdzenia). Ręczne intrinsics dopiero po pomiarze, z
  fallbackiem skalarnym.

## Błędy

- Gorąca ścieżka: bez wyjątków. Niezmienniki → `TE_ASSERT` (aktywne w Debug i
  `profile`, wyłączone w Release).
- Ładowanie i IO: `te::Result<T>` (wartość albo błąd z komunikatem). Nie mieszaj z
  wyjątkami w tej samej warstwie.
- Logowanie: `TE_LOG_INFO/WARN/ERROR` (własny cienki wrapper, kanały: core, render, rail, sim…).

## Wątki (plan)

- Start: wszystko na głównym wątku (akumulator stałego kroku + render).
- Architektura od początku pozwala przenieść symulację na osobny wątek: render czyta
  **podwójnie buforowaną migawkę** stanu, nigdy żywe dane symulacji.
- Później system zadań (job system) dla: cullingu, generowania siatek, streamingu
  kafli, niezależnych pociągów w symulacji.

## CMake

- Docelowo `cmake_minimum_required(VERSION 3.25)`, `CMAKE_CXX_STANDARD 20`,
  `CMAKE_CXX_EXTENSIONS OFF`, `CMAKE_EXPORT_COMPILE_COMMANDS ON`.
- Każdy moduł silnika to osobna biblioteka statyczna (`te_core`, `te_rhi`,
  `te_rhi_gl`, `te_render`, `te_rail`, `te_sim`…) z `target_link_libraries`
  odzwierciedlającymi warstwy. CMake pilnuje, że `te_rail` nie linkuje `te_render`.
- Opcje kompilatora w `cmake/CompilerOptions.cmake` jako funkcja
  `te_set_compile_options(target)`, stosowana tylko do naszych targetów (nie do
  zależności).
- Zależności w `cmake/Dependencies.cmake` przez `FetchContent` z przypiętymi tagami.
- `CMakePresets.json`: `windows-debug`, `windows-release`, `windows-profile`,
  `windows-asan`.

## Narzędzia jakości

- MSVC `/W4 /permissive-`, ostrzeżenia jako błędy dla naszych targetów.
- ASan: `/fsanitize=address` w presecie `asan` (MSVC nie ma UBSan, więc niezmienniki
  łapiemy asercjami).
- clang-tidy (przez VS lub LLVM): później, gdy kod urośnie.
- Testy: **doctest** (szybki w kompilacji). Obowiązkowe dla matematyki splajnów,
  grafu torów, integratora fizyki i modeli podzespołów (np. „rozpędzanie 100 t pod
  górę 10‰ daje oczekiwane przyspieszenie ± tolerancja”).
- Profilowanie: **Tracy** (`ZoneScoped` w każdym podsystemie, osobna oś dla ticku
  symulacji i klatki renderu, statystyki GPU przez Tracy GL).
