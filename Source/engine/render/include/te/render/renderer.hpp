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
    float macro = 0.f;         // strength of the world-space macro variation (ground)
    float emissive = 0.f;      // 1 = drawn unlit and bright (lamps)
};

// Scaling of a pack model with a "<name>_shaft" material (chimney, silo, tank...): the shaft is stretched in Y
// (parts above it move up), everything is scaled in XZ, shaft V is recomputed so the texture keeps its tile height.
struct ModelScale {
    float refHeight = 0.f;    // model height at scale 1, metres
    float targetHeight = 0.f; // 0 = keep
    float xz = 1.f;
    float tileV = 0.f;        // metres per texture repeat of the shaft, 0 = keep UV
    float minK = 0.5f, maxK = 2.f; // shaft stretch range
};

// A loaded model: one mesh per material (draw calls = parts).
struct Model {
    std::vector<MeshHandle> parts;
};

// A vehicle model from a .785m file: parts with optional lamp / state variants (see assets/model785.hpp).
struct VehicleModel {
    struct Part {
        MeshHandle mesh;
        i8 light = -1;
        u8 variant = 0;
        u8 group = 0;
        u8 control = 0; // assets::CabControl; 0 = fixed
        u8 motion = 0;  // 0 rotate, 1 move
        float scale = 0.f, offset = 0.f;
        glm::vec3 axis{0.f, 1.f, 0.f};
        glm::vec3 pivot{0.f};
        float minDistance = 0.f, maxDistance = 0.f; // LOD range, 0 = none
        glm::vec3 boundsMin{0.f}, boundsMax{0.f};   // model space (at rest), for picking
    };
    std::vector<Part> parts;
    glm::vec3 boundsMin{0.f};
    glm::vec3 boundsMax{0.f};
    bool hasDriverEye = false;
    glm::vec3 driverEye{0.f};
    std::vector<glm::vec3> smoke; // exhaust points, model space
    std::vector<u8> cabKinds;     // assets::CabControlKind of the generic controls (control - kCtlGeneric)
    std::vector<std::string> cabNames;
    glm::vec3 cabMin{0.f}; // bounds of the cab parts (group 2), empty when none
    glm::vec3 cabMax{0.f};
};

inline constexpr float kVehicleDetailDistance = 300.f; // vehicles farther than this skip interiors and small parts
inline constexpr float kVehicleBoxDistance = 1000.f;   // and farther than this are one box (game side)

struct SpotLight {
    glm::dvec3 position{0.0};
    glm::vec3 direction{0.f, 0.f, 1.f};
    float range = 80.f;
    float cosHalfAngle = 0.95f;
    glm::vec3 color{1.f};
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

// Look of the late PS1 / PS2 era (owner's art direction): warm sun and soft sky ambient lit per vertex,
// sky gradient with warm haze, muted colours, gentle tonemapping, 15-bit colour with ordered dither.
// The hard PS1 effects (low line count, vertex snapping, unfiltered textures) are options, off by default.
struct LookSettings {
    // Defaults chosen by the owner in game (2026-12-09).
    float exposure = 0.55f;
    float saturation = 0.992f; // 1 = unchanged
    float sun = 1.121f;        // multiplies the sun colour
    float ambient = 0.49f;     // multiplies the sky / ground ambient
    float haze = 0.f;          // exponential fog density [1/m]
    float bloom = 0.945f;      // glow strength (0 = off, saves 5 passes)
    float bloomThreshold = 0.466f;
    float warmth = 0.511f;    // colour grade towards warm highlights / cool shadows
    u32 lines = 0;            // PS1: internal render height (0 = full resolution)
    bool vertexSnap = false;  // PS1: vertices snap to the pixel grid
    bool nearestTextures = false;
    float colorLevels = 32.f; // levels per channel after tonemapping (32 = PS1 15-bit), 0 = off
    float dither = 0.861f;    // ordered dither strength in levels (with colorLevels)
    bool fxaa = true;         // anti-aliasing in the tonemap pass
    float sunRays = 0.8f;     // light shafts from the sun (radial blur of the glow), 0 = off

    [[nodiscard]] static LookSettings ps1() {
        return {.lines = 480, .vertexSnap = true, .nearestTextures = true};
    }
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
    [[nodiscard]] Result<Model> loadModel(const std::filesystem::path& gltfPath, const ModelScale* scale = nullptr);

    // Static instances (scenery, sleepers...). Spatially chunked for culling; chunks are drawn up to
    // drawDistance * distanceScale.
    InstanceSetHandle createInstanceSet(MeshHandle mesh, std::span<const Instance> instances,
                                        u32 maxChunkSize = 1024, double cellSize = 128.0, double distanceScale = 1.0);
    void createInstanceSet(const Model& model, std::span<const Instance> instances);
    [[nodiscard]] Result<VehicleModel> loadVehicleModel(const std::filesystem::path& model785Path, usize skin = 0);

    // Destruction is safe while frames are in flight (GL defers internally; the Vulkan
    // backend will queue deletions until the frame fence passes).
    void destroyMesh(MeshHandle mesh);
    void destroyInstanceSet(InstanceSetHandle set);
    // LOD by grid cell: the set draws only cells whose nearest point (xz) is farther than `from` and not
    // farther than `to` (0 = no limit). Two sets over the same cell grid split it without gaps or overlap.
    void setInstanceSetCellRange(InstanceSetHandle set, double from, double to);

    // Per-frame submissions (cleared after render()).
    void drawMesh(MeshHandle mesh, const Instance& instance);
    void drawModel(const Model& model, const Instance& instance) {
        for (MeshHandle part : model.parts) drawMesh(part, instance);
    }
    // Lamp parts draw their _on variant when the bit is set in lightMask, else their _off variant.
    // Other on/off pairs (couplers, hoses) show the _off variant.
    // cabView draws the driver's cab (group 2) instead of the low-poly interior (group 1).
    // controls[i] = value of cab control i (moving parts); empty = all at rest.
    // distance = camera to the vehicle [m], for the parts' LOD ranges. highlight = part index tinted (cab hover).
    void drawVehicleModel(const VehicleModel& model, const Instance& instanceIn, u32 lightMask, bool cabView = false,
                          std::span<const float> controls = {}, float distance = 0.f, int highlight = -1) {
        for (std::size_t pi = 0; pi < model.parts.size(); ++pi) {
            const VehicleModel::Part& p = model.parts[pi];
            Instance instance = instanceIn;
            if (static_cast<int>(pi) == highlight) instance.color = 0xff70e0ffu; // ABGR: warm yellow
            if (p.group == (cabView ? 1 : 2)) continue;
            if ((p.minDistance > 0.f && distance < p.minDistance) || (p.maxDistance > 0.f && distance > p.maxDistance)) continue;
            // LOD: far away no interior and no small details (handrails, lamps, levers)
            if (distance > kVehicleDetailDistance && (p.group != 0 || (p.light < 0 && glm::length(p.boundsMax - p.boundsMin) < 0.5f))) continue;
            if (p.control != 0) {
                const float v = p.control < controls.size() ? controls[p.control] : 0.f;
                const float a = p.scale * v + p.offset;
                if (p.motion == 2 || p.motion == 3) {
                    if ((v > 0.5f) == (p.motion == 2)) drawMesh(p.mesh, instance);
                    continue;
                }
                Instance moved = instance;
                if (p.motion == 0) {
                    const glm::quat r = glm::angleAxis(a * 6.2831853f, p.axis);
                    moved.position += glm::dvec3(instance.rotation * (p.pivot - r * p.pivot));
                    moved.rotation = instance.rotation * r;
                } else {
                    moved.position += glm::dvec3(instance.rotation * (p.axis * a));
                }
                drawMesh(p.mesh, moved);
                continue;
            }
            const bool on = p.light >= 0 && ((lightMask >> p.light) & 1u) != 0;
            if (p.variant == 1 && !on) continue;
            if (p.variant == 2 && on) continue;
            drawMesh(p.mesh, instance);
        }
    }
    void debugLine(const glm::dvec3& a, const glm::dvec3& b, u32 color);

    void render(const Camera& camera, u32 width, u32 height);

    // Recompiles pipelines when files in the shader directory change (throttled).
    void pollShaderHotReload();

    void setQuality(const QualitySettings& q) { m_quality = q; }
    void setLook(const LookSettings& look) { m_look = look; }
    [[nodiscard]] const LookSettings& look() const noexcept { return m_look; }
    // World-space macro variation (grey noise), applied to materials with MaterialDesc::macro > 0.
    void setMacroTexture(rhi::TextureHandle texture) { m_macroTexture = texture; }
    // Equirectangular sky (top row = zenith); null = gradient. Horizon colour is also the fog colour (linear).
    // turn: the picture is rotated by this many turns about the vertical axis (0..1).
    void setSky(rhi::TextureHandle texture, const glm::vec3& horizon, const glm::vec3& zenith, float turn = 0.f) {
        m_skyTexture = texture;
        m_skyTurn = turn;
        m_skyHorizon = horizon;
        m_skyZenith = zenith;
    }
    [[nodiscard]] const QualitySettings& quality() const noexcept { return m_quality; }
    void setSunDirection(const glm::vec3& towardsSun) { m_sunDirection = glm::normalize(towardsSun); }
    // Headlamp cones for the next render (up to 4, cleared after it).
    void addSpotLight(const SpotLight& s) {
        if (m_spots.size() < 4) m_spots.push_back(s);
    }
    void setShowGrid(bool show) { m_showGrid = show; }
    // The void grid sits 1 m + `drop` below y = 0 (under terrain that goes below the station origin).
    void setGridDrop(float drop) { m_gridDrop = drop; }
    [[nodiscard]] const RenderStats& stats() const noexcept { return m_stats; }

private:
    struct Impl;
    explicit Renderer(rhi::Device& device);

    rhi::Device& m_device;
    std::unique_ptr<Impl> m_impl;
    QualitySettings m_quality;
    LookSettings m_look;
    rhi::TextureHandle m_macroTexture;
    glm::vec3 m_sunDirection{0.4f, 0.8f, 0.3f};
    std::vector<SpotLight> m_spots;
    rhi::TextureHandle m_skyTexture;
    float m_skyTurn = 0.f;
    glm::vec3 m_skyHorizon{0.62f, 0.66f, 0.66f};
    glm::vec3 m_skyZenith{0.20f, 0.38f, 0.66f};
    bool m_showGrid = true;
    float m_gridDrop = 0.f;
    RenderStats m_stats;
};

} // namespace te::render
