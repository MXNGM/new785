#pragma once

#include "te/core/result.hpp"
#include "te/dyn/vehicle_def.hpp"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace te::dyn {

struct EngineDef {
    std::string name;
    std::string maker;
    std::string sounds;
    std::string params;
};

[[nodiscard]] Result<EngineDef> parseEngineDef(std::string_view text);
[[nodiscard]] Result<EngineDef> loadEngineDef(const std::filesystem::path& path);
[[nodiscard]] std::map<std::string, EngineDef> loadEngineDir(const std::filesystem::path& dir, std::string* errors = nullptr);
[[nodiscard]] Result<bool> applyEngine(VehicleDef& def, const EngineDef& engine);
// "" = fits; otherwise why it may not match the vehicle's drive (a warning, never a block).
[[nodiscard]] std::string engineWarning(const VehicleDef& def, const EngineDef& engine);

} // namespace te::dyn
