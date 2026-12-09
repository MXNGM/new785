#include "te/osm/station_merge.hpp"

#include "te/world/station_file.hpp"

#include <map>
#include <vector>

namespace te::osm {
namespace {

struct Split {
    std::string station;
    std::vector<std::string> track;
    std::vector<std::string> items;
};

bool isTrackRecord(std::string_view kind) {
    return kind == "gauge" || kind == "s" || kind == "j" || kind == "w" || kind == "t" || kind == "b" || kind == "start" ||
           kind == "c";
}

Split split(std::string_view text) {
    Split out;
    usize pos = 0;
    while (pos < text.size()) {
        usize end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = text.substr(pos, end - pos);
        pos = end + 1;
        if (line.empty() || line[0] == '#') continue;
        const std::string_view kind = line.substr(0, line.find(' '));
        if (kind == "station") out.station = std::string(line);
        else if (isTrackRecord(kind)) out.track.emplace_back(line);
        else out.items.emplace_back(line);
    }
    return out;
}

} // namespace

Result<std::string> canonicalStation(std::string_view text) {
    auto st = world::parseStationFile(text);
    if (!st) return st.error();
    return world::formatStationFile(st.value());
}

Result<MergeResult> mergeRegenerated(std::string_view baseText, std::string_view currentText, std::string_view freshText) {
    auto b = canonicalStation(baseText);
    if (!b) return Error{"base: " + b.error().message};
    auto c = canonicalStation(currentText);
    if (!c) return Error{"current: " + c.error().message};
    auto f = canonicalStation(freshText);
    if (!f) return Error{"generated: " + f.error().message};
    const Split base = split(b.value()), cur = split(c.value()), fresh = split(f.value());

    MergeResult r;
    std::map<std::string, int> count;
    for (const auto& l : base.items) ++count[l];
    for (const auto& l : cur.items) --count[l];
    std::map<std::string, int> removed; // > 0: deleted by hand
    std::vector<std::string> added;
    for (const auto& l : cur.items) {
        auto it = count.find(l);
        if (it->second < 0) {
            added.push_back(l);
            ++it->second;
        }
    }
    for (const auto& [l, n] : count) {
        if (n > 0) removed[l] = n;
    }
    r.keptTrack = base.track != cur.track;
    std::string out = "# 785 station file (te::world::saveStationFile)\n";
    if (!fresh.station.empty()) out += fresh.station + '\n';
    for (const auto& l : r.keptTrack ? cur.track : fresh.track) out += l + '\n';
    for (const auto& l : fresh.items) {
        auto it = removed.find(l);
        if (it != removed.end() && it->second > 0) {
            --it->second;
            ++r.removed;
            continue;
        }
        out += l + '\n';
    }
    for (const auto& l : added) {
        out += l + '\n';
        ++r.added;
    }
    // Order in the file: the parser takes records in any order, but the track block must stay first for `c`.
    auto check = world::parseStationFile(out);
    if (!check) return Error{"merged: " + check.error().message};
    r.text = std::move(out);
    return r;
}

} // namespace te::osm
