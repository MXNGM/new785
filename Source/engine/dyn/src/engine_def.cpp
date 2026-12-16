#include "te/dyn/engine_def.hpp"

#include "te/dyn/vehicle_io.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>

namespace te::dyn {

namespace {

std::string_view trimView(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

} // namespace

namespace {
bool isGeneratorKey(std::string_view key) {
    return key == "diesel.excitation_up_s" || key == "diesel.excitation_down_s" || key == "diesel.hyperbola_speed_ms";
}
bool isMotorKey(std::string_view key) {
    return key == "diesel.continuous_current" || key == "diesel.motor_rise_k" || key == "diesel.motor_tau_s" || key == "diesel.motor_trip_c" ||
           key == "diesel.motor_reset_c";
}
} // namespace

const char* componentExtension(ComponentKind kind) noexcept {
    return kind == ComponentKind::Engine ? ".785.eng" : kind == ComponentKind::Generator ? ".785.gen" : kind == ComponentKind::TractionMotor ? ".785.tm" : ".785.gbx";
}

Result<EngineDef> parseEngineDef(std::string_view text, ComponentKind kind) {
    EngineDef e;
    int lineNo = 0;
    while (!text.empty() || lineNo == 0) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        ++lineNo;
        if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
        line = trimView(line);
        if (line.empty()) {
            e.params += '\n';
            if (nl == std::string_view::npos) break;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return Error{std::format("line {}: expected 'key = value'", lineNo)};
        const std::string_view key = trimView(line.substr(0, eq));
        const std::string_view value = trimView(line.substr(eq + 1));
        if (key == "name") {
            e.name = std::string(value);
            e.params += '\n';
        } else if (key == "maker") {
            e.maker = std::string(value);
            e.params += '\n';
        } else if (key == "sounds") {
            e.sounds = std::string(value);
            e.params += '\n';
        } else if (key.starts_with("info.")) {
            e.info.emplace_back(std::string(key), std::string(value));
            e.params += '\n';
        } else if (kind == ComponentKind::Gearbox) {
            return Error{std::format("line {}: key '{}': no gearbox parameter is supported yet (name, maker only)", lineNo, key)};
        } else if (key.starts_with("diesel.") && key != "diesel.present" && key != "diesel.engineless" &&
                   isGeneratorKey(key) == (kind == ComponentKind::Generator) && isMotorKey(key) == (kind == ComponentKind::TractionMotor)) {
            e.params += std::string(line) + '\n';
        } else {
            return Error{std::format("line {}: key '{}' does not belong in this file (name, maker, sounds, info.*, {})", lineNo, key,
                                     kind == ComponentKind::Generator       ? "diesel.excitation_*, diesel.hyperbola_speed_ms"
                                     : kind == ComponentKind::TractionMotor ? "diesel.continuous_current, diesel.motor_*"
                                                                            : "diesel.* of the engine")};
        }
        if (nl == std::string_view::npos) break;
    }
    if (e.name.empty()) return Error{"missing 'name'"};
    VehicleDef scratch;
    if (auto r = applyVehicleText(scratch, e.params); !r) return Error{r.error().message};
    return e;
}

Result<EngineDef> loadEngineDef(const std::filesystem::path& path, ComponentKind kind) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto r = parseEngineDef(text, kind);
    if (!r) return Error{path.filename().string() + ": " + r.error().message};
    return r;
}

std::map<std::string, EngineDef> loadEngineDir(const std::filesystem::path& dir, std::string* errors, ComponentKind kind) {
    std::map<std::string, EngineDef> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string file = entry.path().filename().string();
        if (!file.ends_with(componentExtension(kind))) continue;
        auto e = loadEngineDef(entry.path(), kind);
        if (!e) {
            if (errors) *errors += e.error().message + "\n";
            continue;
        }
        out[e.value().name] = std::move(e).value();
    }
    return out;
}

void updateRailPower(VehicleDef& def) noexcept {
    if (def.originalMaxPower < 0.0) def.originalMaxPower = def.maxPower;
    double power = def.originalMaxPower;
    if (def.chosenEngineKw > 0.0) {
        double kw = def.chosenEngineKw;
        if (def.chosenGeneratorKw > 0.0) kw = std::min(kw, def.chosenGeneratorKw);
        power = kw * 1000.0 * 0.80; // ASSUMPTION: generator, motors, gear and auxiliaries take 20 % (as in the .fiz import)
    }
    if (def.chosenMotorKw > 0.0) {
        const int count = def.motors > 0 ? def.motors : def.axles;
        power = std::min(power, def.chosenMotorKw * count * 1000.0 * 0.90); // ASSUMPTION: gear and cables 10 %
    }
    def.maxPower = power;
}

Result<bool> applyEngine(VehicleDef& def, const EngineDef& engine) {
    if (!def.diesel.present) return Error{"vehicle has no diesel drive"};
    if (auto r = applyVehicleText(def, engine.params); !r) return r;
    def.diesel.engineless = false;
    def.engineName = engine.name;
    def.chosenEngineKw = infoNumber(engine, "info.power_kw");
    updateRailPower(def);
    return true;
}

Result<bool> applyGenerator(VehicleDef& def, const EngineDef& generator) {
    if (!def.diesel.present) return Error{"vehicle has no diesel drive"};
    if (auto r = applyVehicleText(def, generator.params); !r) return r;
    def.generatorName = generator.name;
    def.chosenGeneratorKw = infoNumber(generator, "info.power_kw");
    updateRailPower(def);
    return true;
}

double infoNumber(const EngineDef& e, std::string_view key) noexcept {
    for (const auto& [k, v] : e.info) {
        if (k != key) continue;
        double x = 0.0;
        if (std::from_chars(v.data(), v.data() + v.size(), x).ec == std::errc{}) return x;
    }
    return 0.0;
}

std::string generatorWarning(const VehicleDef& def, const EngineDef* engine, const EngineDef& generator) {
    if (!def.diesel.present) return "pojazd nie ma napedu spalinowego";
    std::string out;
    double rpm = def.diesel.maxRpm;
    if (engine) {
        VehicleDef scratch = def;
        if (applyVehicleText(scratch, engine->params).ok()) rpm = scratch.diesel.maxRpm;
    }
    const double rated = infoNumber(generator, "info.rated_rpm");
    if (rated > 0.0 && rpm > 0.0 && std::abs(rated - rpm) > 0.1 * rpm) {
        out += std::format("obroty pradnicy {:.0f} wobec {:.0f} obr/min silnika ", rated, rpm);
    }
    const double genKw = infoNumber(generator, "info.power_kw");
    const double engKw = engine ? infoNumber(*engine, "info.power_kw") : 0.0;
    if (genKw > 0.0 && engKw > 0.0 && genKw < 0.8 * engKw) {
        out += std::format("moc pradnicy {:.0f} kW znacznie mniejsza niz silnika {:.0f} kW ", genKw, engKw);
    }
    if (genKw > 0.0 && engKw > 0.0 && genKw > 1.3 * engKw) {
        out += std::format("moc pradnicy {:.0f} kW znacznie wieksza niz silnika {:.0f} kW ", genKw, engKw);
    }
    return out;
}

Result<bool> applyTractionMotor(VehicleDef& def, const EngineDef& motor) {
    if (!def.diesel.present) return Error{"vehicle has no diesel drive"};
    if (auto r = applyVehicleText(def, motor.params); !r) return r;
    def.motorName = motor.name;
    def.chosenMotorKw = infoNumber(motor, "info.power_kw");
    updateRailPower(def);
    return true;
}

double infoMaxNumber(const EngineDef& e, std::string_view key) noexcept {
    double best = 0.0;
    for (const auto& [k, v] : e.info) {
        if (k != key) continue;
        const char* p = v.c_str();
        while (*p) {
            char* end = nullptr;
            const double x = std::strtod(p, &end);
            if (end == p) {
                ++p;
                continue;
            }
            best = std::max(best, x);
            p = end;
        }
    }
    return best;
}

std::string tractionMotorWarning(const VehicleDef& def, const EngineDef* engine, const EngineDef* generator, const EngineDef& motor) {
    if (!def.diesel.present) return "pojazd nie ma napedu spalinowego";
    std::string out;
    const double genV = generator ? infoMaxNumber(*generator, "info.voltage_v") : 0.0;
    const double maxV = infoMaxNumber(motor, "info.max_voltage_v");
    if (genV > 0.0 && maxV > 0.0 && genV > maxV) out += std::format("napiecie pradnicy {:.0f} V wieksze niz dopuszczalne silnika {:.0f} V ", genV, maxV);
    const double kw = infoNumber(motor, "info.power_kw");
    const int count = def.motors > 0 ? def.motors : def.axles;
    double source = 0.0;
    if (engine) source = infoNumber(*engine, "info.power_kw");
    if (generator && infoNumber(*generator, "info.power_kw") > 0.0) {
        const double g = infoNumber(*generator, "info.power_kw");
        source = source > 0.0 ? std::min(source, g) : g;
    }
    if (kw > 0.0 && source > 0.0 && 0.9 * kw * count < 0.9 * 0.8 * source) {
        out += std::format("silniki trakcyjne ({} x {:.0f} kW) ograniczaja moc ponizej mocy silnika spalinowego i pradnicy ", count, kw);
    }
    return out;
}

Result<bool> applyGearbox(VehicleDef& def, const EngineDef& gearbox) {
    def.gearboxName = gearbox.name;
    return true;
}

std::string engineWarning(const VehicleDef& def, const EngineDef& engine) {
    if (!def.diesel.present) return "pojazd nie ma napedu spalinowego";
    VehicleDef changed = def;
    if (auto r = applyVehicleText(changed, engine.params); !r) return r.error().message;
    std::string out;
    const double was = def.diesel.maxRpm, now = changed.diesel.maxRpm;
    if (was > 0.0 && std::abs(now - was) > 0.25 * was) {
        out += std::format("obroty maks. {:.0f} wobec {:.0f} obr/min w pojezdzie (przekladnia, pradnica) ", now, was);
    }
    if (changed.diesel.idleRpm >= changed.diesel.maxRpm) out += "obroty jalowe nie mniejsze niz maksymalne ";
    return out;
}

} // namespace te::dyn
