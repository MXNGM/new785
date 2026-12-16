#include "te/world/scenario_file.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <sstream>

namespace te::world {

Result<Scenario> parseScenario(std::string_view text) {
    std::istringstream in{std::string(text)};
    Scenario out;
    std::string line;
    int lineNo = 0;
    bool versioned = false;
    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream ss(line);
        std::string kind;
        if (!(ss >> kind) || kind[0] == '#') continue;
        if (!versioned && kind != "scenario") return Error{std::format("line {}: expected 'scenario <version>' first", lineNo)};
        bool ok = true;
        if (kind == "scenario") {
            int version = 0;
            ss >> version;
            ok = ss && !versioned && version == 1;
            versioned = true;
        } else if (kind == "station") {
            ss >> out.station;
            ok = static_cast<bool>(ss);
        } else if (kind == "noplayer") {
            out.noPlayer = true;
        } else if (kind == "world") {
            ss >> out.world;
            ok = static_cast<bool>(ss);
        } else if (kind == "switch") {
            long long node = -1;
            int state = -1;
            ss >> node >> state;
            ok = ss && node >= 0 && node < static_cast<long long>(rail::kInvalidId) && (state == 0 || state == 1);
            if (ok) out.switches.push_back({static_cast<rail::NodeId>(node), state == 1});
        } else if (kind == "consist") {
            long long seg = -1;
            ScenarioConsist c;
            int dir = 0;
            ss >> seg >> c.front.s >> dir;
            ok = ss && seg >= 0 && seg <= static_cast<long long>(rail::kInvalidId) - 1 && (dir == 1 || dir == -1);
            for (std::string flag; ok && ss >> flag;) {
                if (flag == "player") {
                    c.player = true;
                } else if (flag == "handbrake") {
                    c.handbrake = true;
                } else {
                    ok = false;
                }
            }
            if (ok) {
                c.front.segment = static_cast<rail::SegmentId>(seg);
                c.front.direction = static_cast<i8>(dir);
                out.consists.push_back(std::move(c));
            }
        } else if (kind == "v") {
            ok = !out.consists.empty();
            std::size_t added = 0;
            for (std::string id; ok && ss >> id; ++added) {
                ScenarioConsist& c = out.consists.back();
                std::string air;
                if (const auto caret = id.find('^'); caret != std::string::npos) {
                    air = id.substr(caret + 1);
                    id.resize(caret);
                }
                auto take = [&](char mark) {
                    std::string value;
                    if (const auto at = id.rfind(mark); at != std::string::npos) {
                        value = id.substr(at + 1);
                        id.resize(at);
                        std::replace(value.begin(), value.end(), '+', ' ');
                    }
                    return value;
                };
                std::string motor = take('~');
                std::string gearbox = take('*');
                std::string generator = take('&');
                std::string engine;
                if (const auto pct = id.find('%'); pct != std::string::npos) {
                    engine = id.substr(pct + 1);
                    std::replace(engine.begin(), engine.end(), '+', ' ');
                    id.resize(pct);
                }
                const auto at = id.find('@');
                c.skins.resize(c.vehicles.size());
                c.engines.resize(c.vehicles.size());
                c.air.resize(c.vehicles.size());
                c.generators.resize(c.vehicles.size());
                c.gearboxes.resize(c.vehicles.size());
                c.tractionMotors.resize(c.vehicles.size());
                c.skins.push_back(at == std::string::npos ? std::string{} : id.substr(at + 1));
                c.engines.push_back(std::move(engine));
                c.air.push_back(std::move(air));
                c.generators.push_back(std::move(generator));
                c.gearboxes.push_back(std::move(gearbox));
                c.tractionMotors.push_back(std::move(motor));
                c.vehicles.push_back(id.substr(0, at));
                ok = !c.vehicles.back().empty();
            }
            ok = ok && added > 0;
        } else {
            ok = false;
        }
        if (!ok) return Error{std::format("line {}: bad '{}' record", lineNo, kind)};
    }
    if (!versioned) return Error{"missing 'scenario <version>' record"};
    if (out.station.empty() && out.world.empty()) return Error{"missing 'station' or 'world' record"};
    for (std::size_t i = 0; i < out.consists.size(); ++i) {
        if (out.consists[i].vehicles.empty()) return Error{std::format("consist {} has no vehicles", i)};
    }
    return out;
}

std::string formatScenario(const Scenario& scenario) {
    std::string out = "scenario 1\n";
    if (!scenario.world.empty()) out += std::format("world {}\n", scenario.world);
    else out += std::format("station {}\n", scenario.station);
    if (scenario.noPlayer) out += "noplayer\n";
    for (const ScenarioSwitch& s : scenario.switches) out += std::format("switch {} {}\n", s.node, s.diverging ? 1 : 0);
    for (const ScenarioConsist& c : scenario.consists) {
        out += std::format("consist {} {:.3f} {}", c.front.segment, c.front.s, c.front.direction < 0 ? -1 : 1);
        if (c.player) out += " player";
        if (c.handbrake) out += " handbrake";
        out += "\nv";
        for (std::size_t i = 0; i < c.vehicles.size(); ++i) {
            out += ' ' + c.vehicles[i];
            if (i < c.skins.size() && !c.skins[i].empty()) out += '@' + c.skins[i];
            if (i < c.engines.size() && !c.engines[i].empty()) {
                std::string engine = c.engines[i];
                std::replace(engine.begin(), engine.end(), ' ', '+');
                out += '%' + engine;
            }
            auto named = [&](const std::vector<std::string>& list, char mark) {
                if (i >= list.size() || list[i].empty()) return;
                std::string name = list[i];
                std::replace(name.begin(), name.end(), ' ', '+');
                out += mark + name;
            };
            named(c.generators, '&');
            named(c.gearboxes, '*');
            named(c.tractionMotors, '~');
            if (i < c.air.size() && !c.air[i].empty()) {
                out += '^' + c.air[i];
            }
        }
        out += '\n';
    }
    return out;
}

Result<Scenario> loadScenarioFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    std::stringstream ss;
    ss << in.rdbuf();
    auto r = parseScenario(ss.str());
    if (!r) return Error{path.filename().string() + ": " + r.error().message};
    return r;
}

Result<bool> saveScenarioFile(const std::filesystem::path& path, const Scenario& scenario) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return Error{"cannot write " + path.string()};
    out << formatScenario(scenario);
    return true;
}

} // namespace te::world
