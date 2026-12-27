#pragma once

#include "te/dyn/vehicle_def.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace te::dyn {

// Polish label of a cab control by its MaSzyna key (e.g. "fuse_bt" -> "Bezpiecznik"); unknown keys get a readable fallback.
[[nodiscard]] std::string cabLabel(std::string_view key);

// Devices every MaSzyna vehicle gets from the control names alone (blowers, heating, radio, anti-slip, brake profiles, horns...).
// Controls already used by an explicit `device =` line of the vehicle are skipped.
[[nodiscard]] std::vector<DeviceDef> autoDevices(const std::vector<std::string>& names, const std::vector<DeviceDef>& explicitDevices);

} // namespace te::dyn
