#include "te/world/mods.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <sstream>

namespace te::world {

rail::TurnoutType TurnoutPrefab::type() const noexcept {
    return {name.c_str(), radius, std::atan(1.0 / ratio)};
}

bool validTurnout(const TurnoutPrefab& t) noexcept {
    return t.radius >= 60.0 && t.radius <= 3000.0 && t.ratio >= 4.5 && t.ratio <= 30.0 && t.gauge > 0.3 &&
           t.gauge < 2.0;
}

Result<std::vector<TurnoutPrefab>> parseTurnoutFile(std::string_view text) {
    std::vector<TurnoutPrefab> out;
    std::istringstream in{std::string(text)};
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream ss(line);
        std::string kind;
        if (!(ss >> kind) || kind[0] == '#') continue;
        TurnoutPrefab t;
        double gaugeMm = 0.0;
        ss >> gaugeMm >> t.radius >> t.ratio >> t.name;
        t.gauge = gaugeMm / 1000.0;
        for (char& c : t.name) c = c == '_' ? ' ' : c;
        if (kind != "turnout" || !ss || !validTurnout(t)) {
            return Error{std::format("line {}: bad turnout record", lineNo)};
        }
        out.push_back(std::move(t));
    }
    return out;
}

std::string formatTurnout(const TurnoutPrefab& t) {
    std::string name = t.name;
    for (char& c : name) c = c == ' ' ? '_' : c;
    return std::format("turnout {:.0f} {:.1f} {:.2f} {}\n", t.gauge * 1000.0, t.radius, t.ratio, name);
}

Result<ConsistFile> parseConsistFile(std::string_view text) {
    ConsistFile out;
    std::istringstream in{std::string(text)};
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream ss(line);
        std::string kind;
        if (!(ss >> kind) || kind[0] == '#') continue;
        std::vector<std::string> ids;
        for (std::string a; ss >> a;) ids.push_back(a);
        if (ids.empty() || (kind != "train" && kind != "cut")) {
            return Error{std::format("line {}: bad '{}' record", lineNo, kind)};
        }
        (kind == "train" ? out.train : out.cut) = std::move(ids);
    }
    return out;
}

std::vector<std::filesystem::path> scanModFiles(const std::filesystem::path& dir, const std::string& ext) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator();
         it.increment(ec)) {
        if (it.depth() >= 5) it.disable_recursion_pending();
        if (it->is_regular_file(ec) && it->path().extension() == ext) out.push_back(it->path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace te::world
