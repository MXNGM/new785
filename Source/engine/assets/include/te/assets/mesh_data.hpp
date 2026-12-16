#pragma once

#include "te/core/types.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace te::assets {

// Uncompressed vertex for now; packed formats (normals 10:10:10:2, half UVs) come
// with glTF import, see .claude/skills/tengine/references/rhi.md.
struct MeshVertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};
static_assert(sizeof(MeshVertex) == 32);

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<u32> indices;
};

// Axis-aligned box centered at the origin with full size `size`.
[[nodiscard]] MeshData makeBox(glm::vec3 size = glm::vec3(1.f));

// RGBA8 packed so that unpackUnorm4x8 in GLSL yields (r, g, b, a).
[[nodiscard]] constexpr u32 rgba(u8 r, u8 g, u8 b, u8 a = 255) noexcept {
    return static_cast<u32>(r) | (static_cast<u32>(g) << 8) | (static_cast<u32>(b) << 16) |
           (static_cast<u32>(a) << 24);
}

} // namespace te::assets
