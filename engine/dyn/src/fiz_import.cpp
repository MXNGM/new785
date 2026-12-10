#include "te/dyn/fiz_import.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace te::dyn {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string readFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string stripComments(std::string_view text) {
    std::string out;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    std::istringstream in{std::string(text)};
    std::string line;
    while (std::getline(in, line)) {
        if (const auto c = line.find("//"); c != std::string::npos) line.resize(c);
        const auto first = line.find_first_not_of(" \t\r");
        if (first != std::string::npos && line[first] == '#') continue;
        out += line;
        out += '\n';
    }
    return out;
}

std::string expandIncludes(std::string_view text, const std::filesystem::path& dir, int depth) {
    std::string src = stripComments(text);
    if (depth > 4) return src;
    std::istringstream in(src);
    std::string out, tok;
    std::vector<std::string> all;
    while (in >> tok) all.push_back(tok);
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (lower(all[i]) != "include" || i + 1 >= all.size()) {
            out += all[i];
            out += ' ';
            continue;
        }
        const std::string file = all[i + 1];
        std::vector<std::string> params;
        std::size_t j = i + 2;
        for (; j < all.size() && lower(all[j]) != "end"; ++j) params.push_back(all[j]);
        std::string inc = readFile(dir / file);
        for (std::size_t p = 0; p < params.size(); ++p) {
            const std::string key = "(p" + std::to_string(p + 1) + ")";
            for (auto at = inc.find(key); at != std::string::npos; at = inc.find(key, at + params[p].size())) inc.replace(at, key.size(), params[p]);
        }
        out += expandIncludes(inc, dir, depth + 1);
        out += ' ';
        i = j;
    }
    return out;
}

using Section = std::map<std::string, std::string>;

std::map<std::string, Section> sections(const std::string& text) {
    std::map<std::string, Section> out;
    std::istringstream in(text);
    std::string tok, cur;
    while (in >> tok) {
        if (tok.ends_with(':') || (tok.ends_with('.') && tok.find('=') == std::string::npos)) {
            cur = lower(tok.substr(0, tok.size() - 1));
            continue;
        }
        const auto eq = tok.find('=');
        if (eq == std::string::npos || cur.empty()) continue;
        out[cur].emplace(lower(tok.substr(0, eq)), tok.substr(eq + 1));
    }
    return out;
}

double num(const Section& s, const char* key, double fallback) {
    const auto it = s.find(key);
    if (it == s.end()) return fallback;
    char* end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    return end == it->second.c_str() ? fallback : v;
}

std::string str(const Section& s, const char* key) {
    const auto it = s.find(key);
    return it == s.end() ? std::string{} : lower(it->second);
}

void axles(const std::string& arrangement, VehicleDef& d) {
    int count = 0, groups = 0;
    for (std::size_t i = 0; i < arrangement.size(); ++i) {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(arrangement[i])));
        int n = 0;
        if (c >= 'A' && c <= 'F') n = c - 'A' + 1;
        else if (c >= '1' && c <= '9') n = c - '0';
        if (n == 0) continue;
        count += n;
        ++groups;
    }
    if (count > 0) d.axles = count;
    d.rigidFrame = groups <= 1;
}

} // namespace

Result<VehicleDef> vehicleDefFromFizText(std::string_view text, const std::filesystem::path& dir) {
    const auto s = sections(expandIncludes(text, dir, 0));
    const auto get = [&](const char* name) -> const Section& {
        static const Section empty;
        const auto it = s.find(name);
        return it == s.end() ? empty : it->second;
    };
    const Section& param = get("param");
    if (param.empty()) return Error{"fiz: no Param. section"};
    const Section& dim = get("dimensions");
    const Section& wheels = get("wheels");
    const Section& brake = get("brake");
    const Section& cntrl = get("cntrl");
    const Section& engine = get("engine");
    const Section& load = get("load");
    (void)load;

    VehicleDef d;
    d.mass = num(param, "m", d.mass);
    d.length = num(dim, "l", d.length);
    d.width = num(dim, "w", d.width);
    d.height = std::min(num(dim, "h", d.height + 1.0) - 1.0, 3.4);
    const double cx = num(dim, "cx", 0.3);
    d.dragArea = std::max(cx, 0.3) * d.width * num(dim, "h", 3.0); // ASSUMPTION: MaSzyna Cx is lower than a real drag coefficient
    d.gauge = num(wheels, "tw", d.gauge);
    axles(str(wheels, "axle"), d);
    const double ad = num(wheels, "ad", 0.0), bd = num(wheels, "bd", 0.0);
    d.axleBase = bd > ad && bd < d.length ? bd : d.rigidFrame && ad > 0.0 ? ad : bd > 0.0 ? bd : d.axleBase;
    if (!(d.axleBase > 0.0 && d.axleBase < d.length)) d.axleBase = d.length * 0.7; // ASSUMPTION: no usable Bd/Ad in the .fiz

    // MaxBP / TareMaxBP: bar in the .fiz (4.4), MPa in old files (0.38).
    const double rawMax = num(brake, "maxbp", 0.0);
    const double unit = rawMax > 0.0 && rawMax < 1.5 ? 10.0 : 1.0;
    const double maxBp = rawMax * unit;
    const double tareBp = num(brake, "taremaxbp", 0.0) * unit;
    const double cylBar = tareBp > 0.0 ? tareBp : maxBp; // empty wagon: load-weighing valve at tare
    double mbf = num(brake, "mbf", 0.0) * 1000.0;
    if (tareBp > 0.0 && maxBp > 0.0) mbf *= tareBp / maxBp;
    // Brake rigging (BCN cylinders of radius BCR, lever ratio BCM, efficiency BRE): shoe force at cylBar;
    // ASSUMPTION: shoe friction 0.15 (cast iron at speed) turns it into the retarding force. MBF only without rigging.
    const double bcn = num(brake, "bcn", 0.0), bcr = num(brake, "bcr", 0.0);
    const double bcm = num(brake, "bcm", num(brake, "bcmlo", 0.0)); // BCMlo: lever ratio of the empty wagon (load-dependent rigging)
    if (bcn > 0.0 && bcr > 0.0 && bcm > 0.0 && cylBar > 0.0) {
        const double shoe = bcn * 3.14159265 * bcr * bcr * cylBar * 1e5 * bcm * num(brake, "bre", 1.0);
        mbf = 0.15 * shoe;
    }
    d.maxBrakeForce = mbf;
    const bool manual = str(cntrl, "manualbrake") == "yes" || str(cntrl, "localbrake") == "manualbrake";
    d.handBrakeForce = manual ? 0.5 * mbf : 0.0; // ASSUMPTION: hand brake about half of the air brake
    const std::string valve = str(brake, "brakevalve");
    // KE (Knorr) is a graduated-release distributor like the ESt; W / K are direct-release triple valves.
    d.air.distributor = valve.empty() || valve == "nobrake" ? Distributor::None
                        : valve == "ke" || valve.starts_with("est") || valve.starts_with("lst") ? Distributor::OerlikonESt
                        : (valve.starts_with("w") || valve.starts_with("k")) ? Distributor::WestinghouseTriple
                                                                              : Distributor::OerlikonESt;
    if (cylBar > 0.0) d.air.maxCylinder = cylBar;
    const std::string handle = str(cntrl, "brakehandle");
    d.air.driverValve = handle == "fv4a" || handle == "fvel6" || handle == "fd1" ? DriverValve::OerlikonFV4a
                        : handle.empty()                                         ? DriverValve::None
                                                                                 : DriverValve::WestinghouseW;
    d.air.independentBrake = str(cntrl, "localbrake") == "pneumaticbrake";
    if (str(cntrl, "brakedelays").find('p') != std::string::npos && str(cntrl, "brakedelays").find('g') == std::string::npos) {
        d.air.applyTime = 4.0;
        d.air.releaseTime = 17.0;
    }
    if (d.air.driverValve != DriverValve::None) {
        d.air.mainVolume = 800.0;                                            // ASSUMPTION
        d.air.compressorRate = num(brake, "compressorspeed", 0.057) * 1000.0; // ASSUMPTION: m^3/s of free air
        d.air.governorOn = num(brake, "mincp", 7.0);
        d.air.governorOff = num(brake, "maxcp", 8.0);
    }

    double ft = num(engine, "ftmax", 0.0);
    const double pmax = num(engine, "pmax", 0.0);
    const double pwr = std::max(num(param, "pwr", 0.0), pmax);
    const std::string engineType = str(engine, "enginetype");
    const bool hasEngine = ft > 0.0 || (!engineType.empty() && engineType != "none" && engineType != "dumb");
    if (hasEngine && pwr > 0.0) {
        if (ft <= 0.0) ft = 0.25 * d.mass * 9.81; // ASSUMPTION: no Ftmax (e.g. induction motors), 0.25 g of the mass
        d.maxTractiveForce = ft;
        d.maxPower = pwr * 1000.0 * 0.8; // ASSUMPTION: engine power -> rail power
        d.maxSpeed = num(param, "vmax", 0.0) / 3.6;
        d.adhesionMass = d.mass;
        d.adhesion = 0.33;
        d.notches = static_cast<int>(num(cntrl, "mcpn", 10.0));
        d.sander = num(param, "sandcap", 0.0) > 0.0;
        const std::string type = str(engine, "enginetype");
        d.diesel.present = type.find("de") != std::string::npos || type.find("diesel") != std::string::npos;
    }
    return d;
}

Result<VehicleDef> vehicleDefFromFiz(const std::filesystem::path& fizFile) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(fizFile, ec)) return Error{"no " + fizFile.string()};
    auto r = vehicleDefFromFizText(readFile(fizFile), fizFile.parent_path());
    if (!r) return r;
    r.value().name = fizFile.stem().string();
    return r;
}

} // namespace te::dyn
