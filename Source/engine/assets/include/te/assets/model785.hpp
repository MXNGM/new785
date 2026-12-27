#pragma once

#include "te/assets/mesh_data.hpp"
#include "te/core/result.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace te::assets {

struct Model785Material {
    std::string name;
    std::string texture; // relative to the .785m file; empty = flat colour
    bool skin = false;   // texture comes from the chosen skin (skins/<name>.dds)
    bool emissive = false;
    glm::vec4 color{1.f};
    u8 skinSlot = 1; // MaSzyna replaceable texture 1..4; slot N > 1 = skins/<name>,N.dds
};

constexpr i8 kNoLight = -1;
constexpr u8 kAlways = 0, kWhenOn = 1, kWhenOff = 2;
constexpr u8 kExterior = 0, kInterior = 1, kCab = 2; // kInterior: low-poly, seen from outside; kCab: driver view

// Moving cab parts (levers, switches, needles) follow a value from the game: angle or shift =
// (scale * value + offset) turns (rot) or metres (mov). Lamp switches: kCtlLamp + lamp bit.
enum CabControl : u8 {
    kCtlNone = 0, kCtlThrottle, kCtlBrakeValve, kCtlIndependent, kCtlReverser, kCtlSpeed, kCtlBrakeCylinder, kCtlBrakePipe,
    kCtlMainReservoir, kCtlEngineRevs, kCtlOilPressure, kCtlHorn, kCtlReleaser, kCtlFuelPump, kCtlOilPump, kCtlInstrumentLight,
    kCtlCabLight, kCtlMotorOverload, kCtlVigilanceWarn, kCtlCabSignal, kCtlWheel, kCtlStarter, kCtlStop, kCtlVigilanceReset,
    kCtlBogie1, kCtlBogie2,     // bogie swivel [rad] about the vertical axis (e3d bogie1 / bogie2)
    kCtlCoupler1, kCtlCoupler2, // 1 = coupled at that end (e3d coupler<N>_on shown, coupler<N>_off hidden)
    kCtlBattery, kCtlSand,
    kCtlLamp = 32,
    kCtlGeneric = 64,        // kCtlGeneric + i: control i of Model785::cabControls (per vehicle table)
    kCtlGenericCount = 64,
    kCtlCount = 128
};
enum CabControlKind : u8 { kCabButton = 0, kCabSwitch = 1, kCabLamp = 2, kCabGauge = 3, kCabLever = 4,
                           kCabSelector = 5, // stepped knob, whole values 1..10 (radio channel)
                           kCabKnob = 6 };   // continuous knob 0..1 (radio volume)
struct Model785CabControl {
    std::string name; // key of the .mmd cab block, lower case
    u8 kind = kCabSwitch;
};
constexpr u8 kMotionRotate = 0, kMotionMove = 1, kMotionVisible = 2, kMotionHidden = 3; // visible: shown while value > 0.5, hidden: while <= 0.5

struct Model785Part {
    std::string name;
    u32 material = 0;
    i8 light = kNoLight; // 0..5 headlamp <end><pos>, 6..11 end signal <end><pos>
    u8 variant = kAlways;
    u8 group = kExterior;
    u8 control = kCtlNone;
    u8 motion = kMotionRotate;
    float scale = 0.f;
    float offset = 0.f;
    glm::vec3 axis{0.f, 1.f, 0.f}; // model space: rotation axis or move direction
    glm::vec3 pivot{0.f};          // model space: rotation centre
    float minDistance = 0.f;       // LOD: drawn from this camera distance [m]
    float maxDistance = 0.f;       // up to this one, 0 = no limit
    MeshData mesh;
};

struct Model785 {
    std::vector<Model785Material> materials;
    std::vector<Model785Part> parts;
    glm::vec3 boundsMin{0.f};
    glm::vec3 boundsMax{0.f};
    bool hasDriverEye = false;
    glm::vec3 driverEye{0.f}; // seated driver eye in cab 1, model space
    std::vector<Model785CabControl> cabControls; // generic controls (kCtlGeneric + index), at most kCtlGenericCount
    std::vector<glm::vec3> smoke; // exhaust points (e3d smokesource*), model space
};

// Paintings of a vehicle, listed in model/skins.txt ("stem<TAB>number[<TAB>model[<TAB>file]]" per line).
// The first one is the default. A painting may pick another model of the vehicle (model/<model>.785m, a variant
// such as an ST44 with three horns) and share its texture with another painting (model/skins/<file>.dds).
struct SkinEntry {
    std::string stem;   // unique id of the painting
    std::string number; // painted number, typed by the player
    std::string model{}; // "" = model.785m
    std::string file{};  // "" = stem

    [[nodiscard]] const std::string& texture() const noexcept { return file.empty() ? stem : file; }
    [[nodiscard]] std::string modelFile() const { return (model.empty() ? std::string("model") : model) + ".785m"; }
};
[[nodiscard]] std::vector<SkinEntry> loadSkinList(const std::filesystem::path& modelDir);
[[nodiscard]] Result<bool> saveSkinList(const std::filesystem::path& modelDir, const std::vector<SkinEntry>& skins);

[[nodiscard]] std::vector<u8> encodeModel785(const Model785& model);
[[nodiscard]] Result<Model785> decodeModel785(std::span<const u8> bytes);
[[nodiscard]] Result<Model785> loadModel785(const std::filesystem::path& path);
[[nodiscard]] Result<bool> saveModel785(const std::filesystem::path& path, const Model785& model);

} // namespace te::assets
