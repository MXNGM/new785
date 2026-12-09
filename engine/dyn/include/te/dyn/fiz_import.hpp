#pragma once

// MaSzyna physics files (.fiz, with `include file p1 p2 end`) -> VehicleDef. Values MaSzyna does not give
// keep the VehicleDef defaults; guessed conversions are marked ASSUMPTION in the source.

#include "te/core/result.hpp"
#include "te/dyn/vehicle_def.hpp"

#include <filesystem>
#include <string_view>

namespace te::dyn {

[[nodiscard]] Result<VehicleDef> vehicleDefFromFizText(std::string_view text, const std::filesystem::path& dir = {});
[[nodiscard]] Result<VehicleDef> vehicleDefFromFiz(const std::filesystem::path& fizFile);

} // namespace te::dyn
