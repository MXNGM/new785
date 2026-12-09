# RHI: renderer w OpenGL, gotowy na Vulkana

Cel: teraz piszemy backend OpenGL 4.5, ale interfejs `te::rhi` ma kształt Vulkana,
żeby backend Vulkan był później „drugą implementacją”, a nie przepisaniem renderera.

## Zasady interfejsu

1. **Brak globalnego stanu.** Wszystko przez obiekty: `Device`, `Buffer`, `Texture`,
   `Sampler`, `Shader`, `Pipeline`, `BindGroup`, `CommandList`.
   Wewnątrz są to uchwyty (`rhi::BufferHandle` itd.).
2. **Zasoby tworzone z opisów** (`BufferDesc`, `TextureDesc`, `PipelineDesc`),
   niemutowalne po utworzeniu (poza zawartością buforów i tekstur).
3. **Pipeline = pełny stan**: shadery, układ wierzchołków, blend, depth, raster,
   topologia, format targetów. Tworzone raz (przy ładowaniu), nie w trakcie klatki.
   W GL backend przy `bindPipeline` ustawia tylko różnice stanu (cache stanu).
4. **Bind groups** (odpowiednik descriptor setów): grupa 0 to dane klatki (kamera,
   światło), grupa 1 to materiał, grupa 2 to obiekt/instancje. W GL mapujemy je na
   stałe zakresy bindingów UBO/SSBO/tekstur
   (np. grupa 0 → binding 0–3, grupa 1 → 4–11…).
5. **Command lists**: renderer nagrywa komendy (`beginRenderPass`, `bindPipeline`,
   `bindGroup`, `drawIndexedInstanced`, `drawIndirect`…), potem `submit`.
   W GL backend wykonuje je przy submit. W Vulkanie trafią do `VkCommandBuffer`.
6. **Render passy jawne**: `beginRenderPass(desc)` z targetami i akcjami load/store/clear.
   Żadnego niejawnego „aktualnego framebuffera”.
7. **Bariery i przejścia stanów** deklarujemy w API (`textureBarrier(tex, from, to)`),
   nawet jeśli w GL są prawie no-op (`glMemoryBarrier` tam, gdzie trzeba).
8. **Ramki w locie**: interfejs zakłada 2–3 klatki w locie. Dynamiczne bufory
   (UBO per klatka, instancje) są pierścieniowe (persistent mapped + fence w GL).
9. **Brak luźnych uniformów** (`glUniform*` jest zakazane). Dane idą przez UBO (std140)
   albo SSBO (std430), a struktury C++ odpowiadają im 1:1 (`static_assert` na
   rozmiar i offsety).

## Backend OpenGL

- **OpenGL 4.5 core + DSA** (`glCreateBuffers`, `glNamedBufferStorage`,
  `glTextureStorage2D`, `glVertexArrayVertexBuffer`…). Bez starego bind-to-edit.
- `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)` oraz **reversed-Z** z depth `D32F`
  (`glDepthFunc(GL_GREATER)`, clear depth = 0). Daje to głębię jak w Vulkanie i
  precyzję na dystansach wielu km.
- Jeden VAO per format wierzchołka (nie per mesh), bufory podpinane przez
  `glVertexArrayVertexBuffer`. Najlepiej duże współdzielone bufory geometrii
  (mega-buffer z offsetami), co przygotowuje pod `multi-draw-indirect`.
- `GL_KHR_debug` w Debug z callbackiem do logu i nazwami obiektów (`glObjectLabel`).
- Synchronizacja: `glFenceSync` per klatka w locie.

## Shadery

- GLSL `#version 450`, pisany tak, żeby kompilował się też do SPIR-V (glslang):
  - zawsze jawne `layout(binding = N)` i `layout(location = N)`,
  - bloki UBO/SSBO z nazwą instancji, bez luźnych uniformów,
  - wspólny nagłówek `common.glsl` z makrem `TE_BINDING(group, slot)`, które w GL
    przelicza się na płaski binding, a w Vulkanie na `set = group, binding = slot`.
- Includy rozwiązuje nasz preprocesor (prosty `#include`) albo shaderc później.
- Hot reload shaderów w Debug.

## Renderer (nad RHI)

- Rysujemy **względem kamery**: pozycje świata w double, w render offset do kamery
  liczony w double i rzutowany na float.
- **Instancing** dla wszystkiego, co się powtarza: podkłady, słupy trakcyjne, drzewa,
  znaki. Tor nie składa się z tysięcy obiektów, tylko z kilku instancjonowanych drawów
  na kafel.
- **Frustum culling** (na CPU, AVX-friendly SoA AABB), później occlusion/HiZ.
- **LOD** dla modeli i terenu. Dystanse rysowania sterowane ustawieniami.
- Sortowanie po kluczu (pipeline → materiał → mesh), żeby minimalizować zmiany stanu.
- Budżet startowy: < 2000 draw calli na klatkę, cel w dłuższej perspektywie to
  multi-draw-indirect.
- Debug draw (linie, osie, splajny torów, AABB) jako osobny lekki system.

## Słabe GPU: GTX 960 / 2 GB VRAM (minimum)

- **Budżet VRAM ≤ 1.5 GB** na presecie niskim. Renderer liczy zajętość (bufory,
  tekstury, targety) i pokazuje ją w panelu debug. Przekroczenie budżetu to błąd.
- **Tekstury zawsze skompresowane** (BC1 kolor bez alfy, BC3/BC7 z alfą, BC5
  normalne, BC4 maski). Konwersja przy imporcie/zapisie w edytorze, nie w runtime.
- **Streaming mipów**: duże tekstury ładowane od najmniejszego mipa, wyższe
  doczytywane wg odległości i budżetu.
- **Presety jakości** (niski / średni / wysoki / ultra): rozdzielczość cieni,
  dystans rysowania, gęstość scenerii, rozmiar tekstur, MSAA/FXAA.
- Render targety oszczędnie: na niskim forward (bez grubego G-buffera), HDR w
  `R11G11B10F`, a nie `RGBA16F`, gdzie się da.
- Wierzchołki kompaktowe: pozycje lokalne meshy jako `float` lub skwantowane,
  normalne i tangenty spakowane (np. `A2B10G10R10` / oktaedryczne), UV w `half`.
- Teren: heightmapa + geometria siatki współdzielona (clipmapy/quadtree),
  nie unikalne siatki na każdy kawałek.
