#pragma once

// Renderer on top of te::rhi. Owns frame passes (HDR scene -> tonemap), static
// instance sets with chunk culling, per-frame dynamic meshes and debug lines.
// Knows nothing about trains or simulation: callers hand it positions in double.

#include "te/core/handle.hpp"
#include "te/core/result.hpp"
#include "te/assets/mesh_data.hpp"
#include "te/assets/texture_data.hpp"
#include "te/render/camera.hpp"
#include "te/rhi/device.hpp"

#include <glm/gtc/quaternion.hpp>

#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace te::render {

using assets::makeBox;
using assets::MeshData;
using assets::MeshVertex;
using assets::rgba;

struct MeshTag {};
struct MaterialTag {};
struct InstanceSetTag {};
using MeshHandle = Handle<MeshTag>;
using MaterialHandle = Handle<MaterialTag>;
using InstanceSetHandle = Handle<InstanceSetTag>;

struct MaterialDesc {
    rhi::TextureHandle albedo; // null = white
    glm::vec4 baseColor{1.f};  // linear, multiplies the texture
};

// A loaded model: one mesh per material (draw calls = parts).
struct Model {
    std::vector<MeshHandle> parts;
};

struct Instance {
    glm::dvec3 position{0.0};
    glm::quat rotation{1.f, 0.f, 0.f, 0.f};
    glm::vec3 scale{1.f};
    u32 color = 0xffffffffu;
};

enum class QualityPreset : u8 { Low, Medium, High, Ultra };

struct QualitySettings {
    QualityPreset preset = QualityPreset::High;
    float renderScale = 1.f;      // internal resolution multiplier
    double drawDistance = 6000.0; // meters, for static instance chunks

    [[nodiscard]] static QualitySettings forPreset(QualityPreset preset);
};

// PlayStation 1 look (owner's art direction): low line count with pixelated upscale, vertex
// snapping, partly affine UVs, nearest texture sampling, 15-bit colour with ordered dither, linear fog.
struct PsxSettings {
    bool enabled = true;
    u32 lines = 480;          // internal render height (0 = use renderScale)
    bool snap = true;         // vertices snap to the internal pixel grid
    float affine = 0.35f;     // 0 = perspective-correct UVs, 1 = full PS1 warping
    float colorLevels = 32.f; // per channel after tonemapping (32 = 15-bit colour), 0 = off
    float dither = 1.f;       // ordered dither strength in levels
    float fogStart = 350.f;   // meters
    float fogEnd = 2600.f;
};

struct RenderStats {
    u32 drawCalls = 0;
    u32 chunksTotal = 0;
    u32 chunksVisible = 0;
    u32 instancesDrawn = 0;
    u32 debugLines = 0;
    std::string shaderError; // last hot-reload error, empty if OK
};

class Renderer {
public:
    [[nodiscard]] static Result<std::unique_ptr<Renderer>> create(rhi::Device& device,
                                                                  const std::filesystem::path& shaderDir);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Vertices are packed on upload (20 B: float3 position, 10:10:10:2 normal, half2 UV).
    MeshHandle createMesh(const MeshData& data, const std::string& name, MaterialHandle material = {});
    rhi::TextureHandle createTexture(const assets::TextureData& data, const std::string& name);
    MaterialHandle createMaterial(const MaterialDesc& desc);
    // Loads a glTF model, its cooked DDS textures (cached by path) and materials.
    [[nodiscard]] Result<Model> loadModel(const std::filesystem::path& gltfPath);

    // Static instances (scenery, sleepers...). Spatially chunked for culling; chunks are drawn up to
    // drawDistance * distanceScale.
    InstanceSetHandle createInstanceSet(MeshHandle mesh, std::span<const Instance> instances,
                                        u32 maxChunkSize = 1024, double cellSize = 128.0, double distanceScale = 1.0);
    void createInstanceSet(const Model& model, std::span<const Instance> instances);

    // Destruction is safe while frames are in flight (GL defers internally; the Vulkan
    // backend will queue deletions until the frame fence passes).
    void destroyMesh(MeshHandle mesh);
    void destroyInstanceSet(InstanceSetHandle set);

    // Per-frame submissions (cleared after render()).
    void drawMesh(MeshHandle mesh, const Instance& instance);
    void drawModel(const Model& model, const Instance& instance) {
        for (MeshHandle part : model.parts) drawMesh(part, instance);
    }
    void debugLine(const glm::dvec3& a, const glm::dvec3& b, u32 color);

    void render(const Camera& camera, u32 width, u32 height);

    // Recompiles pipelines when files in the shader directory change (throttled).
    void pollShaderHotReload();

    void setQuality(const QualitySettings& q) { m_quality = q; }
    void setPsx(const PsxSettings& p) { m_psx = p; }
    [[nodiscard]] const PsxSettings& psx() const noexcept { return m_psx; }
    [[nodiscard]] const QualitySettings& quality() const noexcept { return m_quality; }
    void setSunDirection(const glm::vec3& towardsSun) { m_sunDirection = glm::normalize(towardsSun); }
    void setShowGrid(bool show) { m_showGrid = show; }
    [[nodiscard]] const RenderStats& stats() const noexcept { return m_stats; }

private:
    struct Impl;
    explicit Renderer(rhi::Device& device);

    rhi::Device& m_device;
    std::unique_ptr<Impl> m_impl;
    QualitySettings m_quality;
    PsxSettings m_psx;
    glm::vec3 m_sunDirection{0.4f, 0.8f, 0.3f};
    bool m_showGrid = true;
    RenderStats m_stats;
};

} // namespace te::render
