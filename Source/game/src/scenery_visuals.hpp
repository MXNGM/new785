#pragma once

// Static station scenery (M5) as GPU objects: grass, roads and buildings merged into meshes per
// 256 m chunk (float vertices relative to the chunk origin), instanced trees, connector strips.
// Ground level is y = 0 (rail head of generated stations at 0.45).
// Trees: models from pack/<pack>/tree/trees.txt (fallback: procedural cones); model, rotation and
// size are picked from the position with a fixed seed, so every load looks the same.
// Fences: models from pack/<pack>/fence/fences.txt, repeated and stretched along each piece
// (fallback: procedural posts with a wire mesh or concrete panels).

#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"
#include "te/world/connector.hpp"
#include "te/world/scenery.hpp"

#include <glm/vec3.hpp>

#include <array>
#include <filesystem>
#include <span>
#include <vector>

namespace game {

struct SceneryVisualStats {
    te::u32 meshes = 0;
    te::u32 trees = 0;
    te::u32 fencePieces = 0;
    te::u32 zoneTrees = 0;
    te::u32 triangles = 0;
};

inline constexpr double kStreamChunk = 1024.0;

struct SceneryChunkSource {
    std::vector<std::array<te::world::Point2, 3>> ground;
    std::vector<std::pair<te::world::Road, std::size_t>> roads;
    std::vector<te::world::Building> buildings;
    std::vector<te::world::Tree> trees;
    std::vector<te::world::Fence> fences;
    std::vector<te::world::PaintCell> paint;
    std::vector<te::u32> segments;
    std::vector<te::world::VegetationZone> zones;
};

struct SceneryChunkBuild {
    struct Mesh {
        te::render::MeshData mesh;
        glm::dvec3 origin{0.0};
        int material = 0;
        const char* name = "";
        double from = 0.0, to = 0.0;
    };
    std::vector<Mesh> meshes;
    std::vector<std::vector<te::render::Instance>> trees, impostors;
    std::array<std::vector<te::render::Instance>, te::world::kFenceKinds> fencePieces;
};

struct SceneryChunkGpu {
    std::vector<te::render::MeshHandle> meshes;
    std::vector<te::render::InstanceSetHandle> sets;
};

class SceneryVisuals {
public:
    void setCarpetDistance(double d) noexcept { m_carpetDistance = d; }
    void setConnectorStrips(bool on) noexcept { m_connectorStrips = on; }
    void prepareChunks(te::render::Renderer& renderer, const std::filesystem::path& assetsDir);
    [[nodiscard]] SceneryChunkBuild buildChunk(const SceneryChunkSource& source, const te::rail::TrackNetwork& track, int cx, int cz,
                                              std::span<const te::world::Tree> extraTrees = {}) const;
    [[nodiscard]] SceneryChunkGpu uploadChunk(te::render::Renderer& renderer, SceneryChunkBuild& build);
    [[nodiscard]] SceneryChunkBuild buildFarChunk(const SceneryChunkSource& source, int cx, int cz) const;
    void uploadMesh(te::render::Renderer& renderer, SceneryChunkBuild::Mesh& mesh, SceneryChunkGpu& gpu) const;
    void uploadInstances(te::render::Renderer& renderer, SceneryChunkBuild& build, SceneryChunkGpu& gpu) const;
    static void destroyChunk(te::render::Renderer& renderer, SceneryChunkGpu& gpu);

    void rebuild(te::render::Renderer& renderer, const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                 std::span<const te::world::Connector> connectors, const std::filesystem::path& assetsDir);
    void clear(te::render::Renderer& renderer);
    // Fences of the simulation (editable), rebuilt on their own when they change.
    void rebuildFences(te::render::Renderer& renderer, std::span<const te::world::Fence> fences,
                       const std::filesystem::path& assetsDir);
    // Trees of the vegetation zones (game/src/vegetation.hpp), rebuilt on their own when zones change.
    void rebuildZoneTrees(te::render::Renderer& renderer, std::span<const te::world::Tree> trees,
                          const std::filesystem::path& assetsDir);
    // Ground paint of the simulation (editable), rebuilt on its own when it changes.
    void rebuildPaint(te::render::Renderer& renderer, std::span<const te::world::PaintCell> paint,
                      const std::filesystem::path& assetsDir);
    // Grass tufts near the camera (GrassField), replaced as the camera moves.
    void rebuildGrass(te::render::Renderer& renderer, std::span<const te::world::Tree> tufts, const std::filesystem::path& assetsDir);
    [[nodiscard]] const SceneryVisualStats& stats() const noexcept { return m_stats; }

private:
    void createShared(te::render::Renderer& renderer, const std::filesystem::path& assetsDir);
    // carpet: meshes of the far forest LOD go here (nullptr = no far LOD, e.g. grass)
    te::u32 addTrees(te::render::Renderer& renderer, std::span<const te::world::Tree> trees,
                     std::vector<te::render::InstanceSetHandle>& sets, std::vector<te::render::MeshHandle>* carpet = nullptr);
    void loadFenceModels(te::render::Renderer& renderer, const std::filesystem::path& assetsDir);
    void treeInstances(std::span<const te::world::Tree> list, std::vector<std::vector<te::render::Instance>>& trees,
                       std::vector<std::vector<te::render::Instance>>& impostors) const;
    void uploadTreeSets(te::render::Renderer& renderer, const std::vector<std::vector<te::render::Instance>>& trees,
                        const std::vector<std::vector<te::render::Instance>>& impostors, std::vector<te::render::InstanceSetHandle>& sets,
                        bool carpet, te::u32* count) const;
    [[nodiscard]] te::render::MaterialHandle chunkMaterial(int index) const;

    bool m_shared = false;
    double m_carpetDistance = 1500.0;
    bool m_connectorStrips = true;
    te::render::MaterialHandle m_grass;
    te::render::MaterialHandle m_palette;
    te::render::MaterialHandle m_roads;
    te::render::MaterialHandle m_facades;
    te::render::MaterialHandle m_roofs;
    std::vector<te::render::MaterialHandle> m_classMats;    // chunk kind 100 + class * (tints + 1) + tint
    std::vector<te::render::MaterialHandle> m_roofKindMats; // chunk kind 40 + roof kind index
    te::render::MaterialHandle m_fenceMesh;
    std::array<te::render::MaterialHandle, te::world::kPaintMaterials> m_paintMaterials; // grass slot = m_grass
    std::vector<te::render::InstanceSetHandle> m_paintSets;
    std::vector<te::render::MeshHandle> m_paintMeshes;
    std::vector<te::render::MeshHandle> m_treeMeshes;
    std::array<std::vector<te::u32>, te::world::kTreeVariants> m_treesByKind; // indices into m_treeMeshes
    std::vector<te::render::MeshHandle> m_impostorMeshes; // far LOD (tree_impostor.hpp)
    std::array<std::vector<te::u32>, te::world::kTreeVariants> m_impostorsByKind;
    struct FenceModel {
        te::render::Model model; // empty: procedural fence
        double x0 = 0.0, x1 = 1.0; // one piece along local +X
    };
    std::array<FenceModel, te::world::kFenceKinds> m_fenceModels;
    std::vector<te::render::MeshHandle> m_meshes;
    std::vector<te::render::InstanceSetHandle> m_sets;
    std::vector<te::render::InstanceSetHandle> m_zoneSets;
    std::vector<te::render::MeshHandle> m_zoneMeshes; // far forest carpet of the zone trees
    std::vector<te::render::InstanceSetHandle> m_grassSets;
    std::vector<te::render::InstanceSetHandle> m_fenceSets;
    std::vector<te::render::MeshHandle> m_fenceMeshes;
    SceneryVisualStats m_stats;
};

} // namespace game
