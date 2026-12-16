# world-streaming (`Source/game/src/world_stream.*`, `map_loader.*`)
`loadMap`/`LoadedMap`/`App::applyLoadedMap`, pasek postępu (`m_loadProgress`). `ChunkStore` kawałki 1024 m (S1: 512 m), `SceneryStreamer` (wątki robocze, pełne <= 2,6 km, atrapy <= 8 km, GPU porcjami 4 ms), `SceneryVisuals::buildChunk/buildFarChunk/uploadMesh`, `TrackVisuals::buildChunk(farOnly)`, `VegetationField`. Szybki parser `.stn` (`from_chars`). Edytor stacji: `materializeStreamed`.
Plan S7: LOD `.ldc/.lds/.ldl`, histereza, presety.
