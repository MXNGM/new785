#pragma once

// Import of MaSzyna E3D models into the game's .785m format (model785.hpp).
// Geometry is baked into the model space (Y up, Z along the vehicle, Y = 0 on the rail head), parts are merged
// by (material, light, variant). Source folders are only read.

#include "te/assets/model785.hpp"
#include "te/assets/ps1.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace te::assets {

// Maps a texture name from the E3D (e.g. "tabor/coupler") to a path relative to the output model; "" = none.
using E3dTextureResolver = std::function<std::string(const std::string& name)>;

// Far LOD submodels (min distance > 0) and the drop shadow ("cien") are skipped; parts get `group`.
// Moving cab part from the .mmd: submodel name (lower case) -> control, motion, scale, offset.
struct E3dControl {
    u8 control = kCtlNone;
    u8 motion = kMotionRotate;
    float scale = 0.f;
    float offset = 0.f;
    u8 axis = 1; // local axis of rotation (0 x, 1 y, 2 z); moves go along z
};
using E3dControls = std::map<std::string, E3dControl>;
// Figures (materials under textures/posers/) are skipped too. Lamp bits follow the geometry (left, right, top).
// Submodels whose name starts with wheelPrefix (.mmd animwheelprefix) become wheels turning about their x axis.
[[nodiscard]] Result<Model785> convertE3d(std::span<const u8> e3d, const E3dTextureResolver& resolve, u8 group = kExterior,
                                          const E3dControls* controls = nullptr, const std::string& wheelPrefix = {});

struct E3dSources {
    std::vector<std::string> skins;   // file stems found in <e3d dir>/skins
    std::vector<std::string> normals; // file stems found in <e3d dir>/normals
};
[[nodiscard]] E3dSources scanE3dSources(const std::filesystem::path& e3dFile);

struct E3dImportOptions {
    std::filesystem::path e3dFile;
    std::filesystem::path mmdFile; // "" = the e3d's stem .mmd; its folder is the vehicle folder (cab, textures, sounds)
    std::filesystem::path outDir;  // the vehicle's model/ folder
    std::string modelFile = "model.785m";
    std::vector<SkinEntry> skins;  // chosen paintings, with typed numbers
    std::vector<std::string> normals;
    bool sounds = true;
    Ps1Options ps1;
};

// One .mmd of a MaSzyna vehicle folder: the vehicle in one build (st44-282 with three horns) and its paintings
// (from textures.txt: "<painting>.dds|.mat=<mmd>,<series>,<...>,<name>,...", else by name).
struct VehicleVariant {
    std::string name; // .mmd stem
    std::filesystem::path mmd, e3d;
    std::vector<SkinEntry> skins;
};
// The E3D of `models:` in an .mmd (includes and (pN) expanded); "" = none.
[[nodiscard]] std::filesystem::path mmdModelE3d(const std::filesystem::path& mmd);
// Vehicles of a folder with their variants; the first variant (most paintings) is the default. One vehicle with an
// empty name, except multiple units (textures.txt "!=z,<member>,..."): one vehicle per member (31we-a, 31we-b, ...).
struct VehicleGroup {
    std::string name;
    std::vector<VehicleVariant> variants;
};
[[nodiscard]] std::vector<VehicleGroup> scanVehicleFolder(const std::filesystem::path& dir);
// The whole folder as one vehicle: model.785m (default variant) and <variant>.785m (other models; variants with
// the same E3D, cab and interior share one), all paintings in skins.txt with their variant.
[[nodiscard]] Result<std::string> importVehicleFolder(const std::vector<VehicleVariant>& variants, const std::filesystem::path& outDir,
                                                      bool normals, const Ps1Options& ps1 = {});

// Dds files (stems) in a folder, sorted.
[[nodiscard]] std::vector<std::string> listDds(const std::filesystem::path& dir);
// Adds paintings from srcDir to an existing model folder (model/skins/, model/skins.txt); same stem = replaced.
[[nodiscard]] Result<std::string> addSkins(const std::filesystem::path& modelDir, const std::filesystem::path& srcDir,
                                           const std::vector<SkinEntry>& skins, const Ps1Options* ps1 = nullptr);

// Removes a painting from model/skins.txt and deletes its textures (skins/<file>[,N].dds) and its variant model
// (<model>.785m) when no other painting uses them. model.785m is never deleted.
[[nodiscard]] Result<bool> removeSkin(const std::filesystem::path& modelDir, const std::string& stem);

// Writes outDir/model.785m, outDir/tex, outDir/skins, outDir/normals. Returns a short report.
[[nodiscard]] Result<std::string> importE3d(const E3dImportOptions& options);
// Sounds only: copies the files named in `mmd` to modelDir/sounds and rewrites modelDir/sounds.txt; returns its line count.
int importE3dSounds(const std::filesystem::path& mmd, const std::filesystem::path& modelDir);

} // namespace te::assets
