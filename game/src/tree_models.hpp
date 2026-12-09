#pragma once

// Scenery tree models (assets/mods/scenery/trees/trees.txt, written by tools/tree_pack.py): one texture
// atlas and several low-poly models per tree kind (te::world::Tree::variant).

#include "te/core/result.hpp"
#include "te/render/renderer.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace game {

struct TreeModel {
    std::string name;
    int kind = 0;
    te::render::MeshData mesh;
};

struct TreeModels {
    std::filesystem::path texture; // atlas next to the file
    std::vector<TreeModel> models;
};

// Format, one record per line ('#' comments):
//   texture <file>          atlas, relative to the file
//   model <name> <kind>     starts a model; kind 0 deciduous, 1 conifer, 2 small
//   v x y z nx ny nz u v    vertex [m], y up
//   f a b c                 triangle, vertex indices within the model, counter-clockwise from outside
[[nodiscard]] te::Result<TreeModels> loadTreeModels(const std::filesystem::path& path);

} // namespace game
