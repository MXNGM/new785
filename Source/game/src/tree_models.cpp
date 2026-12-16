#include "tree_models.hpp"

#include <format>
#include <fstream>
#include <sstream>

namespace game {

te::Result<TreeModels> loadTreeModels(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) return te::Error{std::format("cannot open {}", path.string())};
    TreeModels out;
    std::string line;
    int lineNo = 0;
    auto fail = [&](const char* what) { return te::Error{std::format("{}:{}: {}", path.string(), lineNo, what)}; };
    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream s(line);
        std::string kind;
        if (!(s >> kind) || kind[0] == '#') continue;
        if (kind == "texture") {
            std::string file;
            if (!(s >> file)) return fail("texture needs a file name");
            out.texture = path.parent_path() / file;
        } else if (kind == "model") {
            TreeModel m;
            if (!(s >> m.name >> m.kind) || m.kind < 0) return fail("model needs a name and a kind");
            out.models.push_back(std::move(m));
        } else if (kind == "v") {
            if (out.models.empty()) return fail("vertex before model");
            te::render::MeshVertex v{};
            if (!(s >> v.position.x >> v.position.y >> v.position.z >> v.normal.x >> v.normal.y >> v.normal.z >> v.uv.x >> v.uv.y)) {
                return fail("vertex needs 8 numbers");
            }
            out.models.back().mesh.vertices.push_back(v);
        } else if (kind == "f") {
            if (out.models.empty()) return fail("face before model");
            te::render::MeshData& mesh = out.models.back().mesh;
            te::u32 idx[3];
            if (!(s >> idx[0] >> idx[1] >> idx[2])) return fail("face needs 3 indices");
            for (te::u32 i : idx) {
                if (i >= mesh.vertices.size()) return fail("face index out of range");
            }
            mesh.indices.insert(mesh.indices.end(), {idx[0], idx[1], idx[2]});
        } else {
            return fail("unknown record");
        }
    }
    if (out.models.empty()) return te::Error{std::format("{}: no models", path.string())};
    if (out.texture.empty()) return te::Error{std::format("{}: no texture", path.string())};
    return out;
}

} // namespace game
