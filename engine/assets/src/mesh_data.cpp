#include "te/assets/mesh_data.hpp"

namespace te::assets {

MeshData makeBox(glm::vec3 size) {
    const glm::vec3 h = size * 0.5f;
    struct Face {
        glm::vec3 n, u, v;
    };
    // Each face: normal, and two tangent axes so that (u x v) == n (CCW winding).
    const Face faces[6] = {
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
    };
    MeshData mesh;
    mesh.vertices.reserve(24);
    mesh.indices.reserve(36);
    for (const Face& f : faces) {
        const auto base = static_cast<u32>(mesh.vertices.size());
        const glm::vec2 corners[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const glm::vec2& c : corners) {
            const glm::vec3 p = (f.n + f.u * c.x + f.v * c.y) * h;
            mesh.vertices.push_back({p, f.n, c * 0.5f + 0.5f});
        }
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return mesh;
}

} // namespace te::assets
