#include "te/osm/station_merge.hpp"

#include "te/world/station_file.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <vector>

namespace te::osm {
namespace {

struct Split {
    std::string station;
    std::vector<std::string> track;
    std::vector<std::string> items;
    std::vector<std::string> terrain; // hm / hr: always taken from the generated file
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
        else if (kind == "hm" || kind == "hr") out.terrain.emplace_back(line);
        else if (isTrackRecord(kind)) out.track.emplace_back(line);
        else out.items.emplace_back(line);
    }
    return out;
}

using Key = std::array<long long, 13>;

Key segmentKey(const rail::TrackSegment& seg, bool reversed) {
    const auto c = seg.curve.controlPoints();
    Key k{};
    for (usize i = 0; i < 4; ++i) {
        const glm::dvec3& p = c[reversed ? 3 - i : i];
        k[i * 3] = std::llround(p.x * 100.0);
        k[i * 3 + 1] = std::llround(p.y * 100.0);
        k[i * 3 + 2] = std::llround(p.z * 100.0);
    }
    k[12] = std::llround(seg.gauge * 1000.0);
    return k;
}

Key canonicalKey(const rail::TrackSegment& seg) { return std::min(segmentKey(seg, false), segmentKey(seg, true)); }

// Where a segment of one input went in the merged network (and whether it runs the other way there).
struct Placed {
    rail::SegmentId id = rail::kInvalidId;
    bool flipped = false;
};

std::optional<rail::EndRef> mapEnd(const std::vector<Placed>& map, rail::EndRef e) {
    if (e.segment >= map.size() || map[e.segment].id == rail::kInvalidId) return std::nullopt;
    const rail::End end = map[e.segment].flipped ? (e.end == rail::End::Start ? rail::End::Finish : rail::End::Start) : e.end;
    return rail::EndRef{map[e.segment].id, end};
}

// Track of `fresh` with the segment edits between `base` and `current`; false if it does not validate.
bool mergeTrack(const world::StationFile& base, const world::StationFile& cur, const world::StationFile& fresh,
                world::StationFile& out, int& added, int& removed) {
    using namespace rail;
    std::map<Key, int> count;
    for (const TrackSegment& s : base.net.segments()) ++count[canonicalKey(s)];
    for (const TrackSegment& s : cur.net.segments()) --count[canonicalKey(s)];
    std::map<Key, int> deleted = count; // > 0: removed by hand; < 0: drawn by hand
    TrackNetwork net;
    std::map<Key, std::vector<SegmentId>> placed;
    std::vector<Placed> freshMap(fresh.net.segments().size()), curMap(cur.net.segments().size());
    for (SegmentId i = 0; i < fresh.net.segments().size(); ++i) {
        const TrackSegment& s = fresh.net.segment(i);
        const Key k = canonicalKey(s);
        if (auto it = deleted.find(k); it != deleted.end() && it->second > 0) {
            --it->second;
            ++removed;
            continue;
        }
        const SegmentId id = net.addSegment(s.curve, s.gauge);
        net.setSegmentCant(id, s.cantStart, s.cantEnd);
        net.setSegmentNumber(id, s.number);
        freshMap[i] = {id, false};
        placed[k].push_back(id);
    }
    for (SegmentId i = 0; i < cur.net.segments().size(); ++i) {
        const TrackSegment& s = cur.net.segment(i);
        const Key k = canonicalKey(s);
        auto it = count.find(k);
        if (it != count.end() && it->second < 0) {
            ++it->second;
            const SegmentId id = net.addSegment(s.curve, s.gauge);
            net.setSegmentCant(id, s.cantStart, s.cantEnd);
            net.setSegmentNumber(id, s.number);
            curMap[i] = {id, false};
            ++added;
            continue;
        }
        auto p = placed.find(k);
        if (p == placed.end() || p->second.empty()) continue;
        const SegmentId id = p->second.back();
        p->second.pop_back();
        const bool flipped = segmentKey(net.segment(id), false) != segmentKey(s, false);
        curMap[i] = {id, flipped};
        if (!flipped) net.setSegmentCant(id, s.cantStart, s.cantEnd);
        net.setSegmentNumber(id, s.number);
    }
    std::vector<std::array<bool, 2>> used(net.segments().size(), {false, false});
    auto take = [&](const std::vector<Placed>& map, const TrackNetwork& src) {
        for (const TrackNode& n : src.nodes()) {
            const usize count = n.kind == NodeKind::Switch ? 3 : 2;
            std::array<EndRef, 3> ends{};
            bool ok = true;
            for (usize k = 0; k < count && ok; ++k) {
                const auto e = mapEnd(map, n.ends[k]);
                ok = e && !used[e->segment][static_cast<usize>(e->end)];
                if (ok) ends[k] = *e;
            }
            for (usize a = 0; a < count && ok; ++a) {
                for (usize b = a + 1; b < count; ++b) ok = ok && !(ends[a] == ends[b]);
            }
            if (!ok) continue;
            for (usize k = 0; k < count; ++k) used[ends[k].segment][static_cast<usize>(ends[k].end)] = true;
            if (n.kind == NodeKind::Switch) {
                const NodeId id = net.addSwitch(ends[0], ends[1], ends[2]);
                net.setSwitchNumber(id, n.number);
                net.setSwitch(id, n.state);
            } else {
                net.connect(ends[0], ends[1]);
            }
        }
    };
    take(curMap, cur.net);
    take(freshMap, fresh.net);
    auto stopsAt = [](const TrackNetwork& src) {
        std::map<std::pair<long long, long long>, int> at;
        for (SegmentId i = 0; i < src.segments().size(); ++i) {
            for (const End e : {End::Start, End::Finish}) {
                if (!src.segment(i).bufferStop[static_cast<usize>(e)]) continue;
                const glm::dvec3 p = src.endPosition({i, e});
                ++at[{std::llround(p.x * 100.0), std::llround(p.z * 100.0)}];
            }
        }
        return at;
    };
    const auto baseStops = stopsAt(base.net), curStops = stopsAt(cur.net);
    auto stops = [&](const std::vector<Placed>& map, const TrackNetwork& src, bool generated) {
        for (SegmentId i = 0; i < src.segments().size(); ++i) {
            for (const End e : {End::Start, End::Finish}) {
                if (!src.segment(i).bufferStop[static_cast<usize>(e)]) continue;
                const glm::dvec3 p = src.endPosition({i, e});
                const std::pair<long long, long long> key{std::llround(p.x * 100.0), std::llround(p.z * 100.0)};
                if (generated && baseStops.contains(key) && !curStops.contains(key)) continue;
                const auto m = mapEnd(map, {i, e});
                if (m && net.segment(m->segment).nodes[static_cast<usize>(m->end)] == kInvalidId) net.setBufferStop(*m, true);
            }
        }
    };
    stops(curMap, cur.net, false);
    stops(freshMap, fresh.net, true);
    if (!net.validate().empty()) return false;

    out.net = std::move(net);
    out.start = {};
    for (const auto& [map, from] : {std::pair{&curMap, &cur}, std::pair{&freshMap, &fresh}}) {
        const TrackPosition& s = from->start;
        if (s.segment >= map->size() || (*map)[s.segment].id == kInvalidId) continue;
        const Placed& p = (*map)[s.segment];
        const double len = out.net.segment(p.id).curve.length();
        out.start = {p.id, p.flipped ? len - s.s : s.s, static_cast<i8>(p.flipped ? -s.direction : s.direction)};
        break;
    }
    out.connectors.clear();
    for (const auto& [map, from] : {std::pair{&curMap, &cur}, std::pair{&freshMap, &fresh}}) {
        for (const world::Connector& c : from->connectors) {
            world::Connector m = c;
            bool ok = true;
            for (int k = 0; k < c.tracks && ok; ++k) {
                const auto e = mapEnd(*map, c.ends[static_cast<usize>(k)]);
                ok = e.has_value();
                if (ok) m.ends[static_cast<usize>(k)] = *e;
            }
            const bool taken = std::any_of(out.connectors.begin(), out.connectors.end(), [&](const world::Connector& o) {
                return o.ends[0] == m.ends[0] || (o.tracks == 2 && o.ends[1] == m.ends[0]);
            });
            if (ok && !taken && world::validateConnector(out.net, m).empty()) out.connectors.push_back(std::move(m));
        }
    }
    return true;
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
    auto bs = world::parseStationFile(b.value()), cs = world::parseStationFile(c.value()), fs = world::parseStationFile(f.value());
    if (!bs || !cs || !fs) return Error{"merge: station does not parse"};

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
    std::vector<std::string> trackLines = fresh.track;
    if (base.track != cur.track) {
        world::StationFile merged = fs.value();
        if (mergeTrack(bs.value(), cs.value(), fs.value(), merged, r.segmentsAdded, r.segmentsRemoved)) {
            merged.platforms.clear();
            merged.scenery = {};
            trackLines = split(world::formatStationFile(merged)).track;
        } else {
            r.keptTrack = true;
            r.segmentsAdded = r.segmentsRemoved = 0;
            trackLines = cur.track;
        }
    }
    std::string out = "# 785 station file (te::world::saveStationFile)\n";
    if (!fresh.station.empty()) out += fresh.station + '\n';
    for (const auto& l : trackLines) out += l + '\n';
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
    for (const auto& l : fresh.terrain) out += l + '\n';
    // Order in the file: the parser takes records in any order, but the track block must stay first for `c`.
    auto check = world::parseStationFile(out);
    if (!check) return Error{"merged: " + check.error().message};
    r.text = std::move(out);
    return r;
}

} // namespace te::osm
