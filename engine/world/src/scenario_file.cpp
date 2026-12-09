#include "te/world/scenario_file.hpp"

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
            for (std::string id; ok && ss >> id; ++added) out.consists.back().vehicles.push_back(id);
            ok = ok && added > 0;
        } else {
            ok = false;
        }
        if (!ok) return Error{std::format("line {}: bad '{}' record", lineNo, kind)};
    }
    if (!versioned) return Error{"missing 'scenario <version>' record"};
    if (out.station.empty()) return Error{"missing 'station' record"};
    for (std::size_t i = 0; i < out.consists.size(); ++i) {
        if (out.consists[i].vehicles.empty()) return Error{std::format("consist {} has no vehicles", i)};
    }
    return out;
}

std::string formatScenario(const Scenario& scenario) {
    std::string out = "scenario 1\n";
    out += std::format("station {}\n", scenario.station);
    for (const ScenarioConsist& c : scenario.consists) {
        out += std::format("consist {} {:.3f} {}", c.front.segment, c.front.s, c.front.direction < 0 ? -1 : 1);
        if (c.player) out += " player";
        if (c.handbrake) out += " handbrake";
        out += "\nv";
        for (const std::string& id : c.vehicles) out += ' ' + id;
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
