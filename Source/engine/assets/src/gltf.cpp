#include "te/assets/model_data.hpp"

#include "te/core/log.hpp"

#pragma warning(push, 0)
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#pragma warning(pop)

#include <glm/gtc/type_ptr.hpp>

#include <map>
#include <memory>

namespace te::assets {
namespace fs = std::filesystem;
namespace {

struct DataDeleter {
    void operator()(cgltf_data* d) const { cgltf_free(d); }
};

const cgltf_accessor* findAttribute(const cgltf_primitive& p, cgltf_attribute_type type, int index = 0) {
    for (cgltf_size i = 0; i < p.attributes_count; ++i) {
        if (p.attributes[i].type == type && p.attributes[i].index == index) {
            return p.attributes[i].data;
        }
    }
    return nullptr;
}

fs::path resolveTexture(const fs::path& modelDir, const cgltf_texture_view& view) {
    if (!view.texture || !view.texture->image) {
        return {};
    }
    const cgltf_image* image = view.texture->image;
    if (!image->uri && !image->name) {
        return {};
    }
    fs::path uri = image->uri ? image->uri : image->name;
    fs::path dds = modelDir / uri;
    dds.replace_extension(".dds");
    std::error_code ec;
    if (fs::exists(dds, ec)) {
        return dds;
    }
    TE_LOG_WARN("assets", "Texture {} has no cooked .dds (run texcook); using base color only", uri.string());
    return {};
}

struct Builder {
    const cgltf_data* data = nullptr;
    std::map<u32, MeshData> byMaterial;
    u32 defaultMaterial = 0;

    void addPrimitive(const cgltf_primitive& prim, const glm::mat4& world) {
        if (prim.type != cgltf_primitive_type_triangles) {
            return;
        }
        const cgltf_accessor* pos = findAttribute(prim, cgltf_attribute_type_position);
        if (!pos) {
            return;
        }
        const cgltf_accessor* nrm = findAttribute(prim, cgltf_attribute_type_normal);
        const cgltf_accessor* uv = findAttribute(prim, cgltf_attribute_type_texcoord);
        const u32 material = prim.material ? static_cast<u32>(prim.material - data->materials) : defaultMaterial;

        MeshData& mesh = byMaterial[material];
        const auto base = static_cast<u32>(mesh.vertices.size());
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(world)));
        const bool flip = glm::determinant(glm::mat3(world)) < 0.f;

        for (cgltf_size i = 0; i < pos->count; ++i) {
            MeshVertex v{};
            cgltf_accessor_read_float(pos, i, glm::value_ptr(v.position), 3);
            v.position = glm::vec3(world * glm::vec4(v.position, 1.f));
            if (nrm) {
                cgltf_accessor_read_float(nrm, i, glm::value_ptr(v.normal), 3);
                v.normal = glm::normalize(normalMatrix * v.normal);
            }
            if (uv) {
                cgltf_accessor_read_float(uv, i, glm::value_ptr(v.uv), 2);
            }
            mesh.vertices.push_back(v);
        }
        const cgltf_size indexCount = prim.indices ? prim.indices->count : pos->count;
        const usize firstIndex = mesh.indices.size();
        for (cgltf_size i = 0; i + 2 < indexCount; i += 3) {
            u32 tri[3];
            for (int k = 0; k < 3; ++k) {
                tri[k] = base + static_cast<u32>(prim.indices ? cgltf_accessor_read_index(prim.indices, i + k) : i + k);
            }
            if (flip) {
                std::swap(tri[1], tri[2]);
            }
            mesh.indices.insert(mesh.indices.end(), {tri[0], tri[1], tri[2]});
        }
        if (!nrm) {
            // Flat-ish normals: accumulate face normals per vertex.
            for (usize i = firstIndex; i + 2 < mesh.indices.size(); i += 3) {
                MeshVertex& a = mesh.vertices[mesh.indices[i]];
                MeshVertex& b = mesh.vertices[mesh.indices[i + 1]];
                MeshVertex& c = mesh.vertices[mesh.indices[i + 2]];
                const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
                a.normal += n;
                b.normal += n;
                c.normal += n;
            }
            for (usize i = base; i < mesh.vertices.size(); ++i) {
                const float len = glm::length(mesh.vertices[i].normal);
                mesh.vertices[i].normal = len > 0.f ? mesh.vertices[i].normal / len : glm::vec3(0, 1, 0);
            }
        }
    }

    void addNode(const cgltf_node& node) {
        if (node.mesh) {
            glm::mat4 world(1.f);
            cgltf_node_transform_world(&node, glm::value_ptr(world));
            for (cgltf_size i = 0; i < node.mesh->primitives_count; ++i) {
                addPrimitive(node.mesh->primitives[i], world);
            }
        }
        for (cgltf_size i = 0; i < node.children_count; ++i) {
            addNode(*node.children[i]);
        }
    }
};

} // namespace

Result<ModelData> loadGltf(const fs::path& path) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    const std::string pathStr = path.string();
    if (cgltf_parse_file(&options, pathStr.c_str(), &raw) != cgltf_result_success) {
        return Error{"glTF: cannot parse " + pathStr};
    }
    std::unique_ptr<cgltf_data, DataDeleter> data(raw);
    if (cgltf_load_buffers(&options, data.get(), pathStr.c_str()) != cgltf_result_success) {
        return Error{"glTF: cannot load buffers of " + pathStr};
    }

    ModelData model;
    const fs::path dir = path.parent_path();
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const cgltf_material& m = data->materials[i];
        MaterialData md;
        md.name = m.name ? m.name : "";
        if (m.has_pbr_metallic_roughness) {
            md.baseColor = glm::make_vec4(m.pbr_metallic_roughness.base_color_factor);
            md.albedoTexture = resolveTexture(dir, m.pbr_metallic_roughness.base_color_texture);
        }
        model.materials.push_back(std::move(md));
    }
    Builder builder;
    builder.data = data.get();
    builder.defaultMaterial = static_cast<u32>(model.materials.size());
    model.materials.push_back(MaterialData{"default", glm::vec4(1.f), {}});

    if (data->scene || data->scenes_count > 0) {
        const cgltf_scene& scene = data->scene ? *data->scene : data->scenes[0];
        for (cgltf_size i = 0; i < scene.nodes_count; ++i) {
            builder.addNode(*scene.nodes[i]);
        }
    } else {
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            if (!data->nodes[i].parent) {
                builder.addNode(data->nodes[i]);
            }
        }
    }
    for (auto& [material, mesh] : builder.byMaterial) {
        if (!mesh.indices.empty()) {
            model.parts.push_back({std::move(mesh), material});
        }
    }
    if (model.parts.empty()) {
        return Error{"glTF: no triangle meshes in " + pathStr};
    }
    return model;
}

} // namespace te::assets
