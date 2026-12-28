#include "te/render/renderer.hpp"

#include "te/core/clock.hpp"
#include "te/core/log.hpp"
#include "te/core/profiler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "te/assets/model785.hpp"
#include "te/assets/model_data.hpp"

#include <glm/gtc/packing.hpp>

namespace te::render {
namespace fs = std::filesystem;

namespace {

constexpr rhi::Format kHdrFormat = rhi::Format::R11G11B10F;
constexpr rhi::Format kDepthFormat = rhi::Format::D32F;
// Chunks start at a multiple of 16 instances (16 * 48 B = 768 B) so storage
// buffer offsets satisfy any alignment up to 256 B.
constexpr u32 kChunkAlignInstances = 16;
// Linear HDR colours of the default look: warm afternoon sun, haze at the horizon, blue zenith.
constexpr glm::vec3 kSkyColor{0.62f, 0.66f, 0.66f};
constexpr glm::vec3 kZenithColor{0.20f, 0.38f, 0.66f};
constexpr glm::vec3 kSunColor{1.12f, 0.90f, 0.62f};
constexpr glm::vec3 kSkyAmbient{0.34f, 0.35f, 0.38f};
constexpr glm::vec3 kGroundAmbient{0.25f, 0.20f, 0.13f};

// Must match common.glsl (std140).
struct FrameConstants {
    glm::mat4 viewProj;
    glm::mat4 view;
    glm::mat4 proj;
    glm::vec4 gridOrigin;   // xz: camera xz modulo 1000 m, y: camera height
    glm::vec4 sunDirection; // towards the sun
    glm::vec4 sunColor;
    glm::vec4 ambientColor;
    glm::vec4 skyColor;
    glm::vec4 fog; // x: density, y: linear start, z: linear end (0 = exponential)
    glm::vec4 psx;          // xy: vertex snap grid in pixels (0 = off)
    glm::vec4 groundColor;  // ambient from below
    glm::vec4 zenithColor;  // sky gradient top; skyColor is the horizon / haze
    glm::vec4 spotPos[4];   // xyz camera-relative, w: range (0 = off)
    glm::vec4 spotDir[4];   // xyz direction, w: cos of the half angle
    glm::vec4 spotColor[4];
};
static_assert(sizeof(FrameConstants) == 3 * 64 + 21 * 16);

// Must match mesh.vert (std430).
struct GpuInstance {
    glm::vec4 position; // xyz relative to the chunk origin
    glm::vec4 rotation; // quaternion xyzw
    glm::vec3 scale;
    u32 color;
};
static_assert(sizeof(GpuInstance) == 48);

struct DebugVertex {
    glm::vec3 position; // camera-relative
    u32 color;
};

// GPU vertex: 20 B instead of 32 B (matters on 2 GB cards and for bandwidth).
struct PackedVertex {
    glm::vec3 position;
    u32 normal; // snorm 10:10:10:2
    u32 uv;     // half2
};
static_assert(sizeof(PackedVertex) == 20);
static_assert(sizeof(DebugVertex) == 16);

GpuInstance toGpu(const glm::vec3& rel, const Instance& i) {
    return {glm::vec4(rel, 0.f), glm::vec4(i.rotation.x, i.rotation.y, i.rotation.z, i.rotation.w), i.scale,
            i.color};
}

Result<std::string> loadShaderSource(const fs::path& dir, const std::string& file, int depth = 0) {
    if (depth > 8) {
        return Error{"#include nesting too deep: " + file};
    }
    std::ifstream in(dir / file);
    if (!in) {
        return Error{"Cannot open shader: " + (dir / file).string()};
    }
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("#include", 0) == 0) {
            const auto a = line.find('"');
            const auto b = line.rfind('"');
            if (a == std::string::npos || b <= a) {
                return Error{"Bad #include in " + file};
            }
            auto inc = loadShaderSource(dir, line.substr(a + 1, b - a - 1), depth + 1);
            if (!inc) {
                return inc.error();
            }
            out << inc.value() << '\n';
        } else {
            out << line << '\n';
        }
    }
    return out.str();
}

fs::file_time_type newestShaderTime(const fs::path& dir) {
    fs::file_time_type newest{};
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file(ec)) {
            newest = std::max(newest, e.last_write_time(ec));
        }
    }
    return newest;
}

struct Plane {
    glm::vec3 n;
    float d;
};

// Side planes + near plane of a camera-relative view-projection (no far plane).
std::array<Plane, 5> frustumPlanes(const glm::mat4& m) {
    auto row = [&](int r) { return glm::vec4(m[0][r], m[1][r], m[2][r], m[3][r]); };
    const glm::vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    const glm::vec4 raw[5] = {r3 + r0, r3 - r0, r3 + r1, r3 - r1, r3 - r2};
    std::array<Plane, 5> planes{};
    for (int i = 0; i < 5; ++i) {
        const float len = glm::length(glm::vec3(raw[i]));
        planes[i] = {glm::vec3(raw[i]) / len, raw[i].w / len};
    }
    return planes;
}

bool sphereVisible(const std::array<Plane, 5>& planes, const glm::vec3& c, float r) {
    for (const Plane& p : planes) {
        if (glm::dot(p.n, c) + p.d < -r) {
            return false;
        }
    }
    return true;
}

enum PipelineId : u32 { kMesh, kSky, kGrid, kDebugLines, kBloomDown, kBloomBlur, kTonemap, kPipelineCount };

} // namespace

QualitySettings QualitySettings::forPreset(QualityPreset p) {
    switch (p) {
    case QualityPreset::Low: return {p, 0.75f, 1500.0};
    case QualityPreset::Medium: return {p, 1.0f, 3000.0};
    case QualityPreset::High: return {p, 1.0f, 6000.0};
    case QualityPreset::Ultra: return {p, 1.0f, 12000.0};
    }
    return {};
}

struct Renderer::Impl {
    struct Mesh {
        rhi::BufferHandle vertices;
        rhi::BufferHandle indices;
        u32 indexCount = 0;
        float radius = 0.f;
        MaterialHandle material;
    };
    struct Material {
        rhi::TextureHandle albedo;
        rhi::BufferHandle params; // vec4 baseColor, vec4 (macro, 0, 0, 0)
    };
    struct Chunk {
        glm::dvec3 center;
        glm::dvec2 cellMin{0.0}; // grid cell (x, z) of the chunk
        double radius = 0.0;
        u32 first = 0;
        u32 count = 0;
    };
    struct InstanceSet {
        MeshHandle mesh;
        rhi::BufferHandle instances;
        std::vector<Chunk> chunks;
        double distanceScale = 1.0;
        double cellSize = 128.0;
        double cellFrom = 0.0, cellTo = 0.0; // draw cells whose nearest point lies in (from, to]; 0 = no limit
        glm::dvec3 origin{0.0}; // instance positions are relative to this (one origin for the whole multi-draw)
        u32 instanceBytes = 0;
    };
    struct PipelineEntry {
        std::string vsFile;
        std::string fsFile;
        rhi::PipelineDesc desc;
        rhi::PipelineHandle handle;
    };
    struct DebugVertexD {
        glm::dvec3 position;
        u32 color;
    };

    fs::path shaderDir;
    fs::file_time_type shaderStamp{};
    double lastPoll = 0.0;
    std::array<PipelineEntry, kPipelineCount> pipelines;

    HandlePool<Mesh, MeshTag> meshes{64};
    HandlePool<Material, MaterialTag> materials{64};
    std::vector<rhi::TextureHandle> ownedTextures;
    std::unordered_map<std::string, rhi::TextureHandle> textureCache;
    rhi::TextureHandle whiteTexture;
    rhi::TextureHandle blackTexture;
    MaterialHandle defaultMaterial;
    rhi::SamplerHandle linearRepeat;
    rhi::SamplerHandle nearestRepeat;
    rhi::SamplerHandle nearestClamp;
    rhi::SamplerHandle materialSampler;

    // Binds material resources (group 1) if different from the last one.
    void bindMaterial(rhi::CommandList& list, MaterialHandle handle, MaterialHandle& current) {
        if (handle.isNull()) handle = defaultMaterial;
        if (handle == current) return;
        const Material* m = materials.get(handle);
        if (!m) return;
        list.bindTexture(1, 0, m->albedo, materialSampler);
        list.bindUniformBuffer(1, 1, m->params, 0, 2 * sizeof(glm::vec4));
        current = handle;
    }
    HandlePool<InstanceSet, InstanceSetTag> sets{64};

    rhi::TextureHandle hdr;
    rhi::TextureHandle bloomA; // quarter resolution
    rhi::TextureHandle bloomB;
    rhi::TextureHandle depth;
    u32 targetWidth = 0;
    u32 targetHeight = 0;
    rhi::SamplerHandle linearClamp;
    rhi::CommandList cmd;

    std::vector<std::pair<MeshHandle, Instance>> dynamicMeshes;
    std::vector<DebugVertexD> debugVertices;
};

Renderer::Renderer(rhi::Device& device) : m_device(device), m_impl(std::make_unique<Impl>()) {}

Renderer::~Renderer() {
    Impl& s = *m_impl;
    for (auto& p : s.pipelines) {
        m_device.destroyPipeline(p.handle);
    }
    s.meshes.forEach([&](auto, Impl::Mesh& m) {
        m_device.destroyBuffer(m.vertices);
        m_device.destroyBuffer(m.indices);
    });
    s.sets.forEach([&](auto, Impl::InstanceSet& set) { m_device.destroyBuffer(set.instances); });
    m_device.destroyTexture(s.hdr);
    m_device.destroyTexture(s.depth);
    m_device.destroyTexture(s.bloomA);
    m_device.destroyTexture(s.bloomB);
    m_device.destroySampler(s.linearClamp);
    m_device.destroySampler(s.linearRepeat);
    m_device.destroySampler(s.nearestRepeat);
    m_device.destroySampler(s.nearestClamp);
    s.materials.forEach([&](auto, Impl::Material& m) { m_device.destroyBuffer(m.params); });
    for (rhi::TextureHandle t : s.ownedTextures) {
        m_device.destroyTexture(t);
    }
}

Result<std::unique_ptr<Renderer>> Renderer::create(rhi::Device& device, const fs::path& shaderDir) {
    std::unique_ptr<Renderer> r(new Renderer(device));
    Impl& s = *r->m_impl;
    s.shaderDir = shaderDir;
    s.dynamicMeshes.reserve(1024);
    s.debugVertices.reserve(16384);
    s.linearClamp = device.createSampler({.addressU = rhi::AddressMode::ClampToEdge,
                                          .addressV = rhi::AddressMode::ClampToEdge});
    s.linearRepeat = device.createSampler({.maxAnisotropy = 16.f});
    // PSX: no texture filtering; mips stay (nearest level) so distant ground does not sparkle.
    s.nearestRepeat = device.createSampler({.minFilter = rhi::Filter::Nearest,
                                            .magFilter = rhi::Filter::Nearest,
                                            .mipFilter = rhi::Filter::Nearest});
    s.nearestClamp = device.createSampler({.minFilter = rhi::Filter::Nearest,
                                           .magFilter = rhi::Filter::Nearest,
                                           .mipFilter = rhi::Filter::Nearest,
                                           .addressU = rhi::AddressMode::ClampToEdge,
                                           .addressV = rhi::AddressMode::ClampToEdge});
    s.materialSampler = s.linearRepeat;
    s.whiteTexture = r->createTexture(assets::solidColorTexture(255, 255, 255), "white");
    s.blackTexture = r->createTexture(assets::solidColorTexture(0, 0, 0), "black");
    s.defaultMaterial = r->createMaterial({});

    using rhi::Format;
    rhi::PipelineDesc mesh;
    mesh.debugName = "mesh";
    mesh.vertexLayout.buffers = {{sizeof(PackedVertex), false}};
    mesh.vertexLayout.attributes = {
        {0, 0, Format::RGB32F, 0}, {1, 0, Format::RGB10A2_SNORM, 12}, {2, 0, Format::RG16F, 16}};
    s.pipelines[kMesh] = {"mesh.vert", "mesh.frag", mesh, {}};

    rhi::PipelineDesc sky;
    sky.debugName = "sky";
    sky.cullMode = rhi::CullMode::None;
    sky.depthTest = false;
    sky.depthWrite = false;
    s.pipelines[kSky] = {"sky.vert", "sky.frag", sky, {}};

    rhi::PipelineDesc grid;
    grid.debugName = "grid";
    grid.topology = rhi::Topology::TriangleStrip;
    grid.cullMode = rhi::CullMode::None;
    grid.depthWrite = false;
    grid.blend = rhi::BlendMode::Alpha;
    s.pipelines[kGrid] = {"grid.vert", "grid.frag", grid, {}};

    rhi::PipelineDesc lines;
    lines.debugName = "debug_lines";
    lines.topology = rhi::Topology::Lines;
    lines.cullMode = rhi::CullMode::None;
    lines.depthWrite = false;
    lines.vertexLayout.buffers = {{sizeof(DebugVertex), false}};
    lines.vertexLayout.attributes = {{0, 0, Format::RGB32F, 0}, {1, 0, Format::RGBA8_UNORM, 12}};
    s.pipelines[kDebugLines] = {"debug_line.vert", "debug_line.frag", lines, {}};

    rhi::PipelineDesc bloom;
    bloom.debugName = "bloom";
    bloom.cullMode = rhi::CullMode::None;
    bloom.depthTest = false;
    bloom.depthWrite = false;
    bloom.depthFormat = Format::Unknown;
    s.pipelines[kBloomDown] = {"fullscreen.vert", "bloom_down.frag", bloom, {}};
    s.pipelines[kBloomBlur] = {"fullscreen.vert", "bloom_blur.frag", bloom, {}};

    rhi::PipelineDesc tonemap;
    tonemap.debugName = "tonemap";
    tonemap.cullMode = rhi::CullMode::None;
    tonemap.depthTest = false;
    tonemap.depthWrite = false;
    tonemap.depthFormat = Format::Unknown;
    tonemap.colorFormat = Format::RGBA8_UNORM;
    s.pipelines[kTonemap] = {"fullscreen.vert", "tonemap.frag", tonemap, {}};

    for (auto& p : s.pipelines) {
        auto vs = loadShaderSource(shaderDir, p.vsFile);
        auto fs = loadShaderSource(shaderDir, p.fsFile);
        if (!vs || !fs) {
            return !vs ? vs.error() : fs.error();
        }
        p.desc.vertexSource = std::move(vs).value();
        p.desc.fragmentSource = std::move(fs).value();
        auto handle = device.createPipeline(p.desc);
        if (!handle) {
            return handle.error();
        }
        p.handle = handle.value();
    }
    s.shaderStamp = newestShaderTime(shaderDir);
    return r;
}

void Renderer::pollShaderHotReload() {
    Impl& s = *m_impl;
    const double now = nowSeconds();
    if (now - s.lastPoll < 0.5) {
        return;
    }
    s.lastPoll = now;
    const auto stamp = newestShaderTime(s.shaderDir);
    if (stamp <= s.shaderStamp) {
        return;
    }
    s.shaderStamp = stamp;
    m_stats.shaderError.clear();
    for (auto& p : s.pipelines) {
        auto vs = loadShaderSource(s.shaderDir, p.vsFile);
        auto fs = loadShaderSource(s.shaderDir, p.fsFile);
        if (!vs || !fs) {
            m_stats.shaderError = (!vs ? vs.error() : fs.error()).message;
            continue;
        }
        rhi::PipelineDesc desc = p.desc;
        desc.vertexSource = std::move(vs).value();
        desc.fragmentSource = std::move(fs).value();
        auto handle = m_device.createPipeline(desc);
        if (!handle) {
            m_stats.shaderError = handle.error().message;
            TE_LOG_ERROR("render", "Shader reload failed: {}", m_stats.shaderError);
            continue;
        }
        m_device.destroyPipeline(p.handle);
        p.handle = handle.value();
        p.desc = std::move(desc);
    }
    if (m_stats.shaderError.empty()) {
        TE_LOG_INFO("render", "Shaders reloaded");
    }
}

rhi::TextureHandle Renderer::createTexture(const assets::TextureData& data, const std::string& name) {
    TE_ASSERT(!data.mips.empty());
    const rhi::TextureHandle t = m_device.createTexture(
        {data.width, data.height, static_cast<u32>(data.mips.size()), data.format, false, name});
    for (u32 m = 0; m < data.mips.size(); ++m) {
        m_device.updateTexture(t, m, data.mips[m].data(), data.mips[m].size());
    }
    m_impl->ownedTextures.push_back(t);
    return t;
}

MaterialHandle Renderer::createMaterial(const MaterialDesc& desc) {
    Impl::Material m;
    m.albedo = desc.albedo.isNull() ? m_impl->whiteTexture : desc.albedo;
    const std::array<glm::vec4, 2> params{desc.baseColor, glm::vec4(desc.macro, desc.emissive, 0.f, 0.f)};
    m.params = m_device.createBuffer(
        {.size = sizeof(params), .usage = rhi::BufferUsage::Uniform, .initialData = params.data(),
         .debugName = "material"});
    return m_impl->materials.create(m);
}

namespace {

void applyModelScale(assets::ModelData& d, const ModelScale& s) {
    int shaft = -1;
    for (usize i = 0; i < d.parts.size(); ++i) {
        const std::string& n = d.materials[d.parts[i].material].name;
        if (n.size() >= 6 && n.compare(n.size() - 6, 6, "_shaft") == 0) shaft = static_cast<int>(i);
    }
    float y0 = 0.f, y1 = 0.f, k = 1.f;
    if (shaft >= 0 && !d.parts[static_cast<usize>(shaft)].mesh.vertices.empty()) {
        const auto& sv = d.parts[static_cast<usize>(shaft)].mesh.vertices;
        y0 = y1 = sv.front().position.y;
        for (const auto& v : sv) {
            y0 = std::min(y0, v.position.y);
            y1 = std::max(y1, v.position.y);
        }
        const float len = y1 - y0;
        if (s.targetHeight > 0.f && len > 0.01f) k = std::clamp((s.targetHeight - (s.refHeight - len)) / len, s.minK, s.maxK);
    } else {
        shaft = -1;
    }
    const float dy = (k - 1.f) * (y1 - y0);
    for (usize i = 0; i < d.parts.size(); ++i) {
        for (auto& v : d.parts[i].mesh.vertices) {
            if (static_cast<int>(i) == shaft) {
                const float ny = y0 + (v.position.y - y0) * k;
                if (s.tileV > 0.f && k != 1.f) v.uv.y = 1.f - (ny - y0) / s.tileV;
                v.position.y = ny;
            } else if (shaft >= 0 && v.position.y >= y1 - 0.001f) {
                v.position.y += dy;
            }
            v.position.x *= s.xz;
            v.position.z *= s.xz;
        }
    }
}

} // namespace

Result<Model> Renderer::loadModel(const fs::path& gltfPath, const ModelScale* scale) {
    auto data = assets::loadGltf(gltfPath);
    if (!data) {
        return data.error();
    }
    if (scale) applyModelScale(data.value(), *scale);
    std::vector<MaterialHandle> materials;
    for (const assets::MaterialData& md : data.value().materials) {
        MaterialDesc desc;
        desc.baseColor = md.baseColor;
        if (!md.albedoTexture.empty()) {
            const std::string key = md.albedoTexture.lexically_normal().string();
            auto it = m_impl->textureCache.find(key);
            if (it == m_impl->textureCache.end()) {
                auto tex = assets::loadDds(md.albedoTexture);
                if (tex) {
                    it = m_impl->textureCache.emplace(key, createTexture(tex.value(), key)).first;
                } else {
                    TE_LOG_WARN("render", "{}", tex.error().message);
                }
            }
            if (it != m_impl->textureCache.end()) {
                desc.albedo = it->second;
            }
        }
        materials.push_back(createMaterial(desc));
    }
    Model model;
    for (const assets::ModelPart& part : data.value().parts) {
        model.parts.push_back(createMesh(part.mesh, gltfPath.stem().string(), materials[part.material]));
    }
    return model;
}

Result<VehicleModel> Renderer::loadVehicleModel(const fs::path& path, usize skin) {
    auto data = assets::loadModel785(path);
    if (!data) return data.error();
    const fs::path dir = path.parent_path();
    const std::vector<assets::SkinEntry> skins = assets::loadSkinList(dir);
    auto texture = [&](const fs::path& file) -> rhi::TextureHandle {
        const std::string key = file.lexically_normal().string();
        auto it = m_impl->textureCache.find(key);
        if (it == m_impl->textureCache.end()) {
            auto tex = assets::loadDds(file);
            if (!tex) {
                TE_LOG_WARN("render", "{}", tex.error().message);
                return {};
            }
            it = m_impl->textureCache.emplace(key, createTexture(tex.value(), key)).first;
        }
        return it->second;
    };
    std::vector<MaterialHandle> materials;
    for (const assets::Model785Material& m : data.value().materials) {
        MaterialDesc desc;
        desc.baseColor = m.color;
        desc.emissive = m.emissive ? 1.f : 0.f;
        if (m.skin && skin < skins.size()) {
            fs::path file = dir / "skins" / (skins[skin].texture() + ".dds");
            if (m.skinSlot > 1) {
                const fs::path slot = dir / "skins" / (skins[skin].texture() + "," + std::to_string(m.skinSlot) + ".dds");
                std::error_code ec;
                if (fs::is_regular_file(slot, ec)) file = slot;
            }
            desc.albedo = texture(file);
        } else if (!m.texture.empty()) {
            desc.albedo = texture(dir / m.texture);
        }
        if (m.skin && desc.albedo.isNull()) desc.baseColor = {0.6f, 0.6f, 0.62f, 1.f};
        materials.push_back(createMaterial(desc));
    }
    VehicleModel out;
    out.boundsMin = data.value().boundsMin;
    out.boundsMax = data.value().boundsMax;
    out.hasDriverEye = data.value().hasDriverEye;
    out.driverEye = data.value().driverEye;
    out.smoke = data.value().smoke;
    for (const assets::Model785CabControl& cc : data.value().cabControls) {
        out.cabKinds.push_back(cc.kind);
        out.cabNames.push_back(cc.name);
    }
    bool cabEmpty = true;
    for (const assets::Model785Part& p : data.value().parts) {
        glm::vec3 lo(0.f), hi(0.f);
        for (std::size_t k = 0; k < p.mesh.vertices.size(); ++k) {
            lo = k == 0 ? p.mesh.vertices[k].position : glm::min(lo, p.mesh.vertices[k].position);
            hi = k == 0 ? p.mesh.vertices[k].position : glm::max(hi, p.mesh.vertices[k].position);
        }
        out.parts.push_back({createMesh(p.mesh, p.name, materials[p.material]), p.light, p.variant, p.group, p.control, p.motion,
                             p.scale, p.offset, p.axis, p.pivot, p.minDistance, p.maxDistance, lo, hi});
        if (p.group == 2) {
            for (const assets::MeshVertex& v : p.mesh.vertices) {
                out.cabMin = cabEmpty ? v.position : glm::min(out.cabMin, v.position);
                out.cabMax = cabEmpty ? v.position : glm::max(out.cabMax, v.position);
                cabEmpty = false;
            }
        }
    }
    return out;
}

void Renderer::createInstanceSet(const Model& model, std::span<const Instance> instances) {
    for (MeshHandle part : model.parts) {
        createInstanceSet(part, instances);
    }
}

MeshHandle Renderer::createMesh(const MeshData& data, const std::string& name, MaterialHandle material) {
    Impl::Mesh mesh;
    mesh.material = material;
    std::vector<PackedVertex> packed;
    packed.reserve(data.vertices.size());
    for (const MeshVertex& v : data.vertices) {
        packed.push_back({v.position, glm::packSnorm3x10_1x2(glm::vec4(v.normal, 0.f)), glm::packHalf2x16(v.uv)});
    }
    mesh.vertices = m_device.createBuffer({.size = packed.size() * sizeof(PackedVertex),
                                           .usage = rhi::BufferUsage::Vertex,
                                           .initialData = packed.data(),
                                           .debugName = name + ".vb"});
    mesh.indices = m_device.createBuffer({.size = data.indices.size() * sizeof(u32),
                                          .usage = rhi::BufferUsage::Index,
                                          .initialData = data.indices.data(),
                                          .debugName = name + ".ib"});
    mesh.indexCount = static_cast<u32>(data.indices.size());
    for (const MeshVertex& v : data.vertices) {
        mesh.radius = std::max(mesh.radius, glm::length(v.position));
    }
    return m_impl->meshes.create(mesh);
}

InstanceSetHandle Renderer::createInstanceSet(MeshHandle meshHandle, std::span<const Instance> instances,
                                              u32 maxChunkSize, double cellSize, double distanceScale) {
    const Impl::Mesh* mesh = m_impl->meshes.get(meshHandle);
    TE_ASSERT(mesh && !instances.empty() && maxChunkSize > 0);
    if (!mesh || instances.empty()) {
        return {};
    }

    // Sort instances into a 2D grid of cells, then split cells into chunks.
    struct Keyed {
        i64 cx, cz;
        u32 index;
    };
    std::vector<Keyed> keyed(instances.size());
    for (u32 i = 0; i < instances.size(); ++i) {
        keyed[i] = {static_cast<i64>(std::floor(instances[i].position.x / cellSize)),
                    static_cast<i64>(std::floor(instances[i].position.z / cellSize)), i};
    }
    std::sort(keyed.begin(), keyed.end(),
              [](const Keyed& a, const Keyed& b) { return a.cx != b.cx ? a.cx < b.cx : a.cz < b.cz; });

    Impl::InstanceSet set;
    set.mesh = meshHandle;
    set.distanceScale = distanceScale;
    set.cellSize = cellSize;
    {
        glm::dvec3 lo(std::numeric_limits<double>::max()), hi(std::numeric_limits<double>::lowest());
        for (const Instance& inst : instances) {
            lo = glm::min(lo, inst.position);
            hi = glm::max(hi, inst.position);
        }
        set.origin = (lo + hi) * 0.5;
    }
    std::vector<GpuInstance> gpu;
    gpu.reserve(instances.size() + instances.size() / 8);

    usize i = 0;
    while (i < keyed.size()) {
        usize end = i;
        while (end < keyed.size() && end - i < maxChunkSize && keyed[end].cx == keyed[i].cx &&
               keyed[end].cz == keyed[i].cz) {
            ++end;
        }
        glm::dvec3 lo(std::numeric_limits<double>::max());
        glm::dvec3 hi(std::numeric_limits<double>::lowest());
        for (usize k = i; k < end; ++k) {
            lo = glm::min(lo, instances[keyed[k].index].position);
            hi = glm::max(hi, instances[keyed[k].index].position);
        }
        Impl::Chunk chunk;
        chunk.center = (lo + hi) * 0.5;
        chunk.cellMin = {static_cast<double>(keyed[i].cx) * cellSize, static_cast<double>(keyed[i].cz) * cellSize};
        while (gpu.size() % kChunkAlignInstances != 0) {
            gpu.push_back(GpuInstance{});
        }
        chunk.first = static_cast<u32>(gpu.size());
        chunk.count = static_cast<u32>(end - i);
        for (usize k = i; k < end; ++k) {
            const Instance& inst = instances[keyed[k].index];
            const glm::dvec3 rel = inst.position - chunk.center;
            const float s = std::max({inst.scale.x, inst.scale.y, inst.scale.z});
            chunk.radius = std::max(chunk.radius, glm::length(rel) + static_cast<double>(mesh->radius * s));
            gpu.push_back(toGpu(glm::vec3(inst.position - set.origin), inst));
        }
        set.chunks.push_back(chunk);
        i = end;
    }
    set.instanceBytes = static_cast<u32>(gpu.size() * sizeof(GpuInstance));
    set.instances = m_device.createBuffer({.size = gpu.size() * sizeof(GpuInstance),
                                           .usage = rhi::BufferUsage::Storage,
                                           .initialData = gpu.data(),
                                           .debugName = "instance_set"});
    if (instances.size() >= 1024) { // small sets (track pieces) are rebuilt often: keep the log quiet
        TE_LOG_INFO("render", "Instance set: {} instances in {} chunks", instances.size(), set.chunks.size());
    }
    return m_impl->sets.create(std::move(set));
}

void Renderer::setInstanceSetCellRange(InstanceSetHandle handle, double from, double to) {
    if (Impl::InstanceSet* set = m_impl->sets.get(handle)) {
        set->cellFrom = from;
        set->cellTo = to;
    }
}

void Renderer::destroyMesh(MeshHandle handle) {
    if (const Impl::Mesh* mesh = m_impl->meshes.get(handle)) {
        m_device.destroyBuffer(mesh->vertices);
        m_device.destroyBuffer(mesh->indices);
        m_impl->meshes.destroy(handle);
    }
}

void Renderer::destroyInstanceSet(InstanceSetHandle handle) {
    if (const Impl::InstanceSet* set = m_impl->sets.get(handle)) {
        m_device.destroyBuffer(set->instances);
        m_impl->sets.destroy(handle);
    }
}

void Renderer::drawMesh(MeshHandle mesh, const Instance& instance) { m_impl->dynamicMeshes.emplace_back(mesh, instance); }

void Renderer::debugLine(const glm::dvec3& a, const glm::dvec3& b, u32 color) {
    m_impl->debugVertices.push_back({a, color});
    m_impl->debugVertices.push_back({b, color});
}

void Renderer::render(const Camera& camera, u32 width, u32 height) {
    TE_PROFILE_ZONE();
    Impl& s = *m_impl;
    const std::string shaderError = std::move(m_stats.shaderError);
    m_stats = RenderStats{};
    m_stats.shaderError = shaderError;
    if (width == 0 || height == 0) {
        s.dynamicMeshes.clear();
        s.debugVertices.clear();
        return;
    }

    // Internal render targets (scaled by quality; PSX mode renders a fixed low line count).
    u32 w = std::max(1u, static_cast<u32>(static_cast<float>(width) * m_quality.renderScale));
    u32 h = std::max(1u, static_cast<u32>(static_cast<float>(height) * m_quality.renderScale));
    if (m_look.lines > 0 && m_look.lines < height) {
        h = m_look.lines;
        w = std::max(1u, static_cast<u32>(static_cast<u64>(width) * h / height));
    }
    s.materialSampler = m_look.nearestTextures ? s.nearestRepeat : s.linearRepeat;
    if (w != s.targetWidth || h != s.targetHeight) {
        m_device.destroyTexture(s.hdr);
        m_device.destroyTexture(s.depth);
        m_device.destroyTexture(s.bloomA);
        m_device.destroyTexture(s.bloomB);
        s.hdr = m_device.createTexture({w, h, 1, kHdrFormat, true, "hdr"});
        s.bloomA = m_device.createTexture({std::max(1u, w / 4), std::max(1u, h / 4), 1, kHdrFormat, true, "bloom_a"});
        s.bloomB = m_device.createTexture({std::max(1u, w / 4), std::max(1u, h / 4), 1, kHdrFormat, true, "bloom_b"});
        s.depth = m_device.createTexture({w, h, 1, kDepthFormat, true, "depth"});
        s.targetWidth = w;
        s.targetHeight = h;
    }

    m_device.setBackbufferSize(width, height);
    m_device.beginFrame();
    rhi::CommandList& cmd = s.cmd;
    cmd.clear();

    const glm::mat4 view = camera.viewRotation();
    const glm::mat4 proj = camera.projection(static_cast<float>(w) / static_cast<float>(h));
    const glm::mat4 viewProj = proj * view;
    const auto planes = frustumPlanes(viewProj);

    const rhi::TransientAllocation frameAlloc = m_device.allocateTransient(sizeof(FrameConstants));
    if (!frameAlloc.data) {
        return;
    }
    {
        auto wrap = [](double v) { return static_cast<float>(v - std::floor(v / 1000.0) * 1000.0); };
        FrameConstants fc;
        fc.viewProj = viewProj;
        fc.view = view;
        fc.proj = proj;
        fc.gridOrigin = {wrap(camera.position.x), static_cast<float>(camera.position.y), wrap(camera.position.z), m_gridDrop};
        fc.sunDirection = glm::vec4(m_sunDirection, 0.f);
        fc.sunColor = glm::vec4(kSunColor * m_look.sun, 0.f);
        fc.ambientColor = glm::vec4(kSkyAmbient * m_look.ambient, 0.f);
        fc.groundColor = glm::vec4(kGroundAmbient * m_look.ambient, 0.f);
        fc.skyColor = glm::vec4(m_skyHorizon, 0.f);
        fc.zenithColor = glm::vec4(m_skyZenith, 0.f);
        fc.fog = {m_look.haze, 0.f, 0.f, 0.f};
        const float snap = m_look.vertexSnap ? 1.f : 0.f;
        fc.psx = {static_cast<float>(w) * snap, static_cast<float>(h) * snap, m_skyTexture.isNull() ? 0.f : 1.f, m_skyTurn};
        // ASSUMPTION: headlamps barely show in daylight; stronger as the sun gets weaker (no night yet)
        const glm::vec3 sun = kSunColor * m_look.sun;
        const float day = std::clamp(1.25f - (sun.r * 0.3f + sun.g * 0.6f + sun.b * 0.1f), 0.15f, 1.f);
        for (std::size_t i = 0; i < 4; ++i) {
            if (i >= m_spots.size()) {
                fc.spotPos[i] = glm::vec4(0.f);
                continue;
            }
            const SpotLight& sp = m_spots[i];
            fc.spotPos[i] = glm::vec4(glm::vec3(sp.position - camera.position), sp.range);
            fc.spotDir[i] = glm::vec4(glm::normalize(sp.direction), sp.cosHalfAngle);
            fc.spotColor[i] = glm::vec4(sp.color * day, 0.f);
        }
        m_spots.clear();
        std::memcpy(frameAlloc.data, &fc, sizeof(fc));
    }
    const rhi::TransientAllocation zeroOrigin = m_device.allocateTransient(sizeof(glm::vec4));
    if (zeroOrigin.data) {
        std::memset(zeroOrigin.data, 0, sizeof(glm::vec4));
    }

    rhi::RenderPassDesc scene;
    scene.color = s.hdr;
    scene.depth = s.depth;
    scene.clearColor[0] = m_skyHorizon.r;
    scene.clearColor[1] = m_skyHorizon.g;
    scene.clearColor[2] = m_skyHorizon.b;
    scene.debugName = "scene";
    cmd.beginRenderPass(scene);
    cmd.bindUniformBuffer(0, 0, frameAlloc);
    cmd.bindTexture(0, 1, m_macroTexture.isNull() ? s.whiteTexture : m_macroTexture, s.linearRepeat);

    // --- Sky gradient ---
    cmd.bindPipeline(s.pipelines[kSky].handle);
    cmd.bindTexture(0, 2, m_skyTexture.isNull() ? s.whiteTexture : m_skyTexture, s.linearRepeat);
    cmd.draw(3);
    ++m_stats.drawCalls;

    // --- Static instance sets ---
    cmd.pushDebugGroup("instance sets");
    MaterialHandle currentMaterial;
    cmd.bindPipeline(s.pipelines[kMesh].handle);
    // One multi-draw per set: every visible chunk is a command whose firstInstance points at its instances.
    struct IndirectCommand {
        u32 indexCount, instanceCount, firstIndex;
        i32 vertexOffset;
        u32 firstInstance;
    };
    static_assert(sizeof(IndirectCommand) == 20);
    std::vector<IndirectCommand> commands;
    s.sets.forEach([&](auto, Impl::InstanceSet& set) {
        const Impl::Mesh* mesh = s.meshes.get(set.mesh);
        if (!mesh) {
            return;
        }
        m_stats.chunksTotal += static_cast<u32>(set.chunks.size());
        commands.clear();
        for (const Impl::Chunk& chunk : set.chunks) {
            const glm::dvec3 relD = chunk.center - camera.position;
            if (glm::length(relD) - chunk.radius > m_quality.drawDistance * set.distanceScale) {
                continue;
            }
            if (set.cellFrom > 0.0 || set.cellTo > 0.0) {
                const glm::dvec2 c(camera.position.x, camera.position.z);
                const glm::dvec2 d = glm::max(glm::max(chunk.cellMin - c, c - (chunk.cellMin + set.cellSize)), glm::dvec2(0.0));
                const double cellDist = glm::length(d);
                if ((set.cellTo > 0.0 && cellDist > set.cellTo) || (set.cellFrom > 0.0 && cellDist <= set.cellFrom)) continue;
            }
            if (!sphereVisible(planes, glm::vec3(relD), static_cast<float>(chunk.radius))) {
                continue;
            }
            commands.push_back({mesh->indexCount, chunk.count, 0, 0, chunk.first});
            ++m_stats.chunksVisible;
            m_stats.instancesDrawn += chunk.count;
        }
        if (commands.empty()) return;
        const rhi::TransientAllocation origin = m_device.allocateTransient(sizeof(glm::vec4));
        const rhi::TransientAllocation indirect = m_device.allocateTransient(static_cast<u32>(commands.size() * sizeof(IndirectCommand)));
        if (!origin.data || !indirect.data) return;
        const glm::vec4 o(glm::vec3(set.origin - camera.position), 0.f);
        std::memcpy(origin.data, &o, sizeof(o));
        std::memcpy(indirect.data, commands.data(), commands.size() * sizeof(IndirectCommand));
        cmd.bindVertexBuffer(0, mesh->vertices);
        s.bindMaterial(cmd, mesh->material, currentMaterial);
        cmd.bindIndexBuffer(mesh->indices, rhi::IndexType::U32);
        cmd.bindUniformBuffer(2, 1, origin);
        cmd.bindStorageBuffer(2, 0, set.instances, 0, set.instanceBytes);
        cmd.drawIndexedIndirect(indirect, static_cast<u32>(commands.size()));
        ++m_stats.drawCalls;
    });
    cmd.popDebugGroup();

    // --- Dynamic meshes (grouped by mesh) ---
    if (!s.dynamicMeshes.empty() && zeroOrigin.data) {
        cmd.pushDebugGroup("dynamic meshes");
        std::sort(s.dynamicMeshes.begin(), s.dynamicMeshes.end(),
                  [](const auto& a, const auto& b) { return a.first.value < b.first.value; });
        cmd.bindUniformBuffer(2, 1, zeroOrigin);
        usize i = 0;
        while (i < s.dynamicMeshes.size()) {
            usize end = i;
            while (end < s.dynamicMeshes.size() && s.dynamicMeshes[end].first == s.dynamicMeshes[i].first) {
                ++end;
            }
            const Impl::Mesh* mesh = s.meshes.get(s.dynamicMeshes[i].first);
            const auto count = static_cast<u32>(end - i);
            const rhi::TransientAllocation inst = m_device.allocateTransient(count * sizeof(GpuInstance));
            if (mesh && inst.data) {
                auto* out = static_cast<GpuInstance*>(inst.data);
                for (usize k = i; k < end; ++k) {
                    const Instance& in = s.dynamicMeshes[k].second;
                    out[k - i] = toGpu(glm::vec3(in.position - camera.position), in);
                }
                cmd.bindPipeline(s.pipelines[kMesh].handle);
                cmd.bindVertexBuffer(0, mesh->vertices);
                s.bindMaterial(cmd, mesh->material, currentMaterial);
                cmd.bindIndexBuffer(mesh->indices, rhi::IndexType::U32);
                cmd.bindStorageBuffer(2, 0, inst);
                cmd.drawIndexed(mesh->indexCount, count);
                ++m_stats.drawCalls;
                m_stats.instancesDrawn += count;
            }
            i = end;
        }
        cmd.popDebugGroup();
    }

    // --- Grid ---
    if (m_showGrid) {
        cmd.bindPipeline(s.pipelines[kGrid].handle);
        cmd.draw(4);
        ++m_stats.drawCalls;
    }

    // --- Debug lines ---
    if (!s.debugVertices.empty()) {
        const auto count = static_cast<u32>(s.debugVertices.size());
        const rhi::TransientAllocation vb = m_device.allocateTransient(count * sizeof(DebugVertex));
        if (vb.data) {
            auto* out = static_cast<DebugVertex*>(vb.data);
            for (u32 k = 0; k < count; ++k) {
                out[k] = {glm::vec3(s.debugVertices[k].position - camera.position), s.debugVertices[k].color};
            }
            cmd.bindPipeline(s.pipelines[kDebugLines].handle);
            cmd.bindVertexBuffer(0, vb.buffer, vb.offset);
            cmd.draw(count);
            ++m_stats.drawCalls;
            m_stats.debugLines = count / 2;
        }
    }
    cmd.endRenderPass();

    // --- Bloom (mid-2000s glow): bright pass to quarter resolution, separable blur ---
    const bool bloomOn = m_look.bloom > 0.f;
    if (bloomOn) {
        auto pass = [&](rhi::TextureHandle target, PipelineId pipeline, rhi::TextureHandle source, glm::vec4 params,
                        const char* name) {
            rhi::RenderPassDesc d;
            d.color = target;
            d.colorLoad = rhi::LoadOp::DontCare;
            d.debugName = name;
            cmd.beginRenderPass(d);
            cmd.bindPipeline(s.pipelines[pipeline].handle);
            cmd.bindTexture(1, 0, source, s.linearClamp);
            const rhi::TransientAllocation a = m_device.allocateTransient(sizeof(glm::vec4));
            if (a.data) {
                std::memcpy(a.data, &params, sizeof(params));
                cmd.bindUniformBuffer(1, 1, a);
            }
            cmd.draw(3);
            ++m_stats.drawCalls;
            cmd.endRenderPass();
        };
        const glm::vec2 texel(4.f / static_cast<float>(w), 4.f / static_cast<float>(h));
        pass(s.bloomA, kBloomDown, s.hdr, {1.f / static_cast<float>(w), 1.f / static_cast<float>(h), m_look.bloomThreshold, 0.f}, "bloom_down");
        for (int i = 0; i < 2; ++i) {
            pass(s.bloomB, kBloomBlur, s.bloomA, {texel.x * (1.f + i), 0.f, 0.f, 0.f}, "bloom_blur_h");
            pass(s.bloomA, kBloomBlur, s.bloomB, {0.f, texel.y * (1.f + i), 0.f, 0.f}, "bloom_blur_v");
        }
    }

    // --- Tonemap to backbuffer ---
    rhi::RenderPassDesc present;
    present.colorLoad = rhi::LoadOp::DontCare;
    present.debugName = "tonemap";
    cmd.beginRenderPass(present);
    cmd.bindPipeline(s.pipelines[kTonemap].handle);
    cmd.bindTexture(1, 0, s.hdr, m_look.lines > 0 ? s.nearestClamp : s.linearClamp);
    cmd.bindTexture(1, 2, bloomOn ? s.bloomA : s.blackTexture, s.linearClamp);
    glm::vec4 sunScreen(0.f);
    {
        const glm::vec4 clip = proj * glm::vec4(glm::mat3(view) * m_sunDirection, 0.f);
        if (clip.w > 1e-4f && bloomOn && m_look.sunRays > 0.f) {
            const glm::vec2 ndc = glm::vec2(clip) / clip.w;
            const float edge = glm::clamp(1.5f - glm::max(std::abs(ndc.x), std::abs(ndc.y)), 0.f, 1.f);
            sunScreen = {ndc.x * 0.5f + 0.5f, ndc.y * 0.5f + 0.5f, m_look.sunRays * edge, static_cast<float>(w) / static_cast<float>(h)};
        }
    }
    const rhi::TransientAllocation presentAlloc = m_device.allocateTransient(4 * sizeof(glm::vec4));
    if (presentAlloc.data) {
        const std::array<glm::vec4, 4> p{glm::vec4(m_look.colorLevels, m_look.dither, m_look.saturation, m_look.exposure),
                                         glm::vec4(m_look.bloom, m_look.warmth, m_look.fxaa ? 1.f : 0.f, 0.f), sunScreen,
                                         glm::vec4(kSunColor * m_look.sun, 0.f)};
        std::memcpy(presentAlloc.data, p.data(), sizeof(p));
        cmd.bindUniformBuffer(1, 1, presentAlloc);
    }
    cmd.draw(3);
    ++m_stats.drawCalls;
    cmd.endRenderPass();

    m_device.submit(cmd);
    m_device.endFrame();

    s.dynamicMeshes.clear();
    s.debugVertices.clear();
}

} // namespace te::render
