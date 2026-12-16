#pragma once

#include "te/core/result.hpp"
#include "te/dyn/vehicle_def.hpp"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace te::dyn {

enum class ComponentKind { Engine, Generator, Gearbox, TractionMotor };

struct EngineDef {
    std::string name;
    std::string maker;
    std::string sounds;
    std::string params;
    std::vector<std::pair<std::string, std::string>> info; // "info.*" keys: data only (power, mass, layout), no simulation effect
};

[[nodiscard]] Result<EngineDef> parseEngineDef(std::string_view text, ComponentKind kind = ComponentKind::Engine);
[[nodiscard]] Result<EngineDef> loadEngineDef(const std::filesystem::path& path, ComponentKind kind = ComponentKind::Engine);
// .785.eng (engines), .785.gen (generators), .785.gbx (gearboxes), .785.tm (traction motors) in one folder.
[[nodiscard]] std::map<std::string, EngineDef> loadEngineDir(const std::filesystem::path& dir, std::string* errors = nullptr,
                                                           ComponentKind kind = ComponentKind::Engine);
[[nodiscard]] const char* componentExtension(ComponentKind kind) noexcept;
[[nodiscard]] Result<bool> applyEngine(VehicleDef& def, const EngineDef& engine);
[[nodiscard]] Result<bool> applyGenerator(VehicleDef& def, const EngineDef& generator);
[[nodiscard]] Result<bool> applyGearbox(VehicleDef& def, const EngineDef& gearbox);
[[nodiscard]] Result<bool> applyTractionMotor(VehicleDef& def, const EngineDef& motor);
// Traction motor vs generator voltage and the power of the chosen engine/generator. "" = fits.
[[nodiscard]] std::string tractionMotorWarning(const VehicleDef& def, const EngineDef* engine, const EngineDef* generator, const EngineDef& motor);
// Largest number in an info.* value ("356/570" -> 570), 0 = none.
[[nodiscard]] double infoMaxNumber(const EngineDef& e, std::string_view key) noexcept;
// "" = fits; otherwise why it may not match the vehicle's drive (a warning, never a block).
[[nodiscard]] std::string engineWarning(const VehicleDef& def, const EngineDef& engine);
// Generator vs the engine in use (the chosen one or the vehicle's own rpm): rated rpm and power. "" = fits.
[[nodiscard]] std::string generatorWarning(const VehicleDef& def, const EngineDef* engine, const EngineDef& generator);
[[nodiscard]] double infoNumber(const EngineDef& e, std::string_view key) noexcept; // leading number of an info.* value, 0 = none

} // namespace te::dyn
