#pragma once

// Vehicle definitions as small text files (.veh): one "key = value" per line, '#' comments,
// friendly units (t, kN, kW, km/h, mm, L, bar, s). Unknown keys are errors (typos must not
// silently fall back to defaults); missing keys keep the VehicleDef defaults.

#include "te/core/result.hpp"
#include "te/dyn/vehicle_def.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace te::dyn {

// Applies "key = value" lines on top of def (no validation of the whole vehicle).
[[nodiscard]] Result<bool> applyVehicleText(VehicleDef& def, std::string_view text);
[[nodiscard]] Result<VehicleDef> parseVehicleDef(std::string_view text);

// Pneumatic wear and leaks chosen in Nowa jazda; the string form "air.pad_wear=0.3,air.main_tightness=0.95,..."
// (no spaces) is what the scenario stores. Volumes 0 = as in the vehicle.
struct AirCondition {
    double padWear = 0.0;
    double cylinder = 1.0, pipe = 1.0, main = 1.0, aux = 1.0;
    double mainL = 0.0, auxL = 0.0;
};
[[nodiscard]] AirCondition parseAirCondition(std::string_view spec);
[[nodiscard]] std::string formatAirCondition(const AirCondition& c);
[[nodiscard]] Result<bool> applyAirCondition(VehicleDef& def, std::string_view spec);
[[nodiscard]] std::string formatVehicleDef(const VehicleDef& def);

[[nodiscard]] Result<VehicleDef> loadVehicleDef(const std::filesystem::path& path);
[[nodiscard]] Result<bool> saveVehicleDef(const std::filesystem::path& path, const VehicleDef& def);

// Built-in definitions (lxd2, sm42, test wagons), keyed by file stem.
[[nodiscard]] std::vector<std::pair<std::string, VehicleDef>> builtinVehicles();

} // namespace te::dyn
