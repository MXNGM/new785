#include "te/dyn/engine_def.hpp"

#include "te/dyn/vehicle_io.hpp"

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

Result<EngineDef> parseEngineDef(std::string_view text) {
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
        } else if (key.starts_with("diesel.") && key != "diesel.present" && key != "diesel.engineless") {
            e.params += std::string(line) + '\n';
        } else {
            return Error{std::format("line {}: key '{}' is not an engine key (name, maker, sounds, diesel.*)", lineNo, key)};
        }
        if (nl == std::string_view::npos) break;
    }
    if (e.name.empty()) return Error{"missing 'name'"};
    VehicleDef scratch;
    if (auto r = applyVehicleText(scratch, e.params); !r) return Error{r.error().message};
    return e;
}

Result<EngineDef> loadEngineDef(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto r = parseEngineDef(text);
    if (!r) return Error{path.filename().string() + ": " + r.error().message};
    return r;
}

std::map<std::string, EngineDef> loadEngineDir(const std::filesystem::path& dir, std::string* errors) {
    std::map<std::string, EngineDef> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string file = entry.path().filename().string();
        if (!file.ends_with(".785.eng")) continue;
        auto e = loadEngineDef(entry.path());
        if (!e) {
            if (errors) *errors += e.error().message + "\n";
            continue;
        }
        out[e.value().name] = std::move(e).value();
    }
    return out;
}

Result<bool> applyEngine(VehicleDef& def, const EngineDef& engine) {
    if (!def.diesel.present) return Error{"vehicle has no diesel drive"};
    if (auto r = applyVehicleText(def, engine.params); !r) return r;
    def.diesel.engineless = false;
    def.engineName = engine.name;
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
