#pragma once

// Far LOD of scenery trees: each model is rasterised on the CPU from two sides (along Z and X) into a
// small RGBA atlas, and drawn as two crossed, double-sided quads (alpha-tested like the cards).

#include "tree_models.hpp"

#include "te/assets/mesh_data.hpp"
#include "te/assets/texture_data.hpp"

#include <span>
#include <vector>

namespace game {

struct ImpostorSource {
    const TreeModel* model = nullptr;
    const std::vector<te::u8>* atlas = nullptr; // RGBA8 of the model's texture atlas
    te::u32 atlasWidth = 0, atlasHeight = 0;
};

struct ImpostorBake {
    te::assets::TextureData texture;              // RGBA8 sRGB with mips
    std::vector<te::assets::MeshData> meshes;     // one per source, in order
};

[[nodiscard]] ImpostorBake bakeImpostors(std::span<const ImpostorSource> sources);

} // namespace game
