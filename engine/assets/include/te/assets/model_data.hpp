#pragma once

// glTF 2.0 import. Node transforms are baked into vertices and primitives that
// share a material are merged into one part (one draw call per material).

#include "te/assets/mesh_data.hpp"
#include "te/core/result.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace te::assets {

struct MaterialData {
    std::string name;
    glm::vec4 baseColor{1.f}; // linear
    // Cooked DDS next to the model (image "x.png" -> "x.dds"); empty = none.
    std::filesystem::path albedoTexture;
};

struct ModelPart {
    MeshData mesh;
    u32 material = 0;
};

struct ModelData {
    std::vector<MaterialData> materials;
    std::vector<ModelPart> parts;
};

[[nodiscard]] Result<ModelData> loadGltf(const std::filesystem::path& path);

} // namespace te::assets
