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
[[nodiscard]] std::string formatVehicleDef(const VehicleDef& def);

[[nodiscard]] Result<VehicleDef> loadVehicleDef(const std::filesystem::path& path);
[[nodiscard]] Result<bool> saveVehicleDef(const std::filesystem::path& path, const VehicleDef& def);

// Built-in definitions (lxd2, sm42, test wagons), keyed by file stem.
[[nodiscard]] std::vector<std::pair<std::string, VehicleDef>> builtinVehicles();

} // namespace te::dyn
