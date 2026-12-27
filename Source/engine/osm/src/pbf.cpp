#include "te/osm/pbf.hpp"

#include <cstring>
#include <format>
#include <fstream>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace te::osm {
namespace {

struct Pb {
    const unsigned char* p;
    const unsigned char* end;

    explicit Pb(std::string_view s)
        : p(reinterpret_cast<const unsigned char*>(s.data())), end(reinterpret_cast<const unsigned char*>(s.data()) + s.size()) {}

    [[nodiscard]] bool more() const noexcept { return p < end; }

    u64 varint() noexcept {
        u64 v = 0;
        unsigned shift = 0;
        while (p < end && shift < 70) {
            const unsigned char b = *p++;
            v |= static_cast<u64>(b & 0x7f) << shift;
            if (!(b & 0x80)) return v;
            shift += 7;
        }
        p = end;
        return v;
    }

    static i64 zigzag(u64 v) noexcept { return static_cast<i64>(v >> 1) ^ -static_cast<i64>(v & 1); }

    std::string_view bytes() noexcept {
        const u64 n = varint();
        if (n > static_cast<u64>(end - p)) {
            p = end;
            return {};
        }
        std::string_view r(reinterpret_cast<const char*>(p), static_cast<usize>(n));
        p += n;
        return r;
    }

    bool field(u32& number, u32& wire) noexcept {
        if (p >= end) return false;
        const u64 key = varint();
        number = static_cast<u32>(key >> 3);
        wire = static_cast<u32>(key & 7);
        return true;
    }

    void skip(u32 wire) noexcept {
        switch (wire) {
        case 0: (void)varint(); break;
        case 1: p = (end - p >= 8) ? p + 8 : end; break;
        case 2: (void)bytes(); break;
        case 5: p = (end - p >= 4) ? p + 4 : end; break;
        default: p = end; break;
        }
    }
};

void packedU64(std::string_view s, std::vector<u64>& out) {
    Pb r(s);
    while (r.more()) out.push_back(r.varint());
}

void packedDelta(std::string_view s, std::vector<i64>& out) {
    Pb r(s);
    i64 acc = 0;
    while (r.more()) {
        acc += Pb::zigzag(r.varint());
        out.push_back(acc);
    }
}

void packedSigned(std::string_view s, std::vector<i64>& out) {
    Pb r(s);
    while (r.more()) out.push_back(Pb::zigzag(r.varint()));
}

struct Strings {
    std::vector<std::string_view> s;
    [[nodiscard]] std::string_view at(u64 i) const noexcept { return i < s.size() ? s[static_cast<usize>(i)] : std::string_view{}; }
};

using Kv = std::span<const u32>;

class Sink {
public:
    virtual ~Sink() = default;
    virtual void node(i64 id, double lat, double lon, Kv kv, const Strings& st) = 0;
    virtual void way(i64 id, Kv kv, const std::vector<i64>& refs, const Strings& st) = 0;
    virtual void relation(i64 id, Kv kv, const std::vector<std::string_view>& roles, const std::vector<i64>& ids,
                          const std::vector<u64>& types, const Strings& st) = 0;
};

void decodeGroup(std::string_view group, const Strings& st, double gran, double latOff, double lonOff, Sink& sink) {
    Pb g(group);
    u32 f = 0, w = 0;
    std::vector<u32> kv;
    std::vector<u64> tmpA, tmpB;
    std::vector<i64> refs;
    while (g.field(f, w)) {
        if (w != 2) {
            g.skip(w);
            continue;
        }
        const std::string_view msg = g.bytes();
        if (f == 1) {
            Pb r(msg);
            i64 id = 0, la = 0, lo = 0;
            tmpA.clear();
            tmpB.clear();
            while (r.field(f, w)) {
                if (f == 1 && w == 0) id = Pb::zigzag(r.varint());
                else if (f == 2 && w == 2) packedU64(r.bytes(), tmpA);
                else if (f == 3 && w == 2) packedU64(r.bytes(), tmpB);
                else if (f == 8 && w == 0) la = Pb::zigzag(r.varint());
                else if (f == 9 && w == 0) lo = Pb::zigzag(r.varint());
                else r.skip(w);
            }
            kv.clear();
            for (usize i = 0; i < tmpA.size() && i < tmpB.size(); ++i) {
                kv.push_back(static_cast<u32>(tmpA[i]));
                kv.push_back(static_cast<u32>(tmpB[i]));
            }
            sink.node(id, 1e-9 * (latOff + gran * static_cast<double>(la)), 1e-9 * (lonOff + gran * static_cast<double>(lo)), kv, st);
        } else if (f == 2) {
            Pb r(msg);
            std::vector<i64> ids, lats, lons, kvs;
            while (r.field(f, w)) {
                if (f == 1 && w == 2) packedDelta(r.bytes(), ids);
                else if (f == 8 && w == 2) packedDelta(r.bytes(), lats);
                else if (f == 9 && w == 2) packedDelta(r.bytes(), lons);
                else if (f == 10 && w == 2) packedSigned(r.bytes(), kvs);
                else r.skip(w);
            }
            usize at = 0;
            const usize n = std::min({ids.size(), lats.size(), lons.size()});
            for (usize i = 0; i < n; ++i) {
                kv.clear();
                while (at < kvs.size() && kvs[at] != 0) {
                    kv.push_back(static_cast<u32>(kvs[at]));
                    if (at + 1 < kvs.size()) kv.push_back(static_cast<u32>(kvs[at + 1]));
                    at += 2;
                }
                ++at;
                sink.node(ids[i], 1e-9 * (latOff + gran * static_cast<double>(lats[i])),
                          1e-9 * (lonOff + gran * static_cast<double>(lons[i])), kv, st);
            }
        } else if (f == 3) {
            Pb r(msg);
            i64 id = 0;
            tmpA.clear();
            tmpB.clear();
            refs.clear();
            while (r.field(f, w)) {
                if (f == 1 && w == 0) id = static_cast<i64>(r.varint());
                else if (f == 2 && w == 2) packedU64(r.bytes(), tmpA);
                else if (f == 3 && w == 2) packedU64(r.bytes(), tmpB);
                else if (f == 8 && w == 2) packedDelta(r.bytes(), refs);
                else r.skip(w);
            }
            kv.clear();
            for (usize i = 0; i < tmpA.size() && i < tmpB.size(); ++i) {
                kv.push_back(static_cast<u32>(tmpA[i]));
                kv.push_back(static_cast<u32>(tmpB[i]));
            }
            sink.way(id, kv, refs, st);
        } else if (f == 4) {
            Pb r(msg);
            i64 id = 0;
            std::vector<i64> roleIds, memIds;
            std::vector<u64> types;
            tmpA.clear();
            tmpB.clear();
            while (r.field(f, w)) {
                if (f == 1 && w == 0) id = static_cast<i64>(r.varint());
                else if (f == 2 && w == 2) packedU64(r.bytes(), tmpA);
                else if (f == 3 && w == 2) packedU64(r.bytes(), tmpB);
                else if (f == 8 && w == 2) packedSigned(r.bytes(), roleIds);
                else if (f == 9 && w == 2) packedDelta(r.bytes(), memIds);
                else if (f == 10 && w == 2) packedU64(r.bytes(), types);
                else r.skip(w);
            }
            kv.clear();
            for (usize i = 0; i < tmpA.size() && i < tmpB.size(); ++i) {
                kv.push_back(static_cast<u32>(tmpA[i]));
                kv.push_back(static_cast<u32>(tmpB[i]));
            }
            std::vector<std::string_view> roles;
            roles.reserve(roleIds.size());
            for (const i64 rid : roleIds) roles.push_back(st.at(static_cast<u64>(rid)));
            sink.relation(id, kv, roles, memIds, types, st);
        }
    }
}

void decodeBlock(std::string_view block, Sink& sink) {
    Pb r(block);
    Strings st;
    std::vector<std::string_view> groups;
    double gran = 100.0, latOff = 0.0, lonOff = 0.0;
    u32 f = 0, w = 0;
    while (r.field(f, w)) {
        if (f == 1 && w == 2) {
            Pb t(r.bytes());
            u32 tf = 0, tw = 0;
            while (t.field(tf, tw)) {
                if (tf == 1 && tw == 2) st.s.push_back(t.bytes());
                else t.skip(tw);
            }
        } else if (f == 2 && w == 2) {
            groups.push_back(r.bytes());
        } else if (f == 17 && w == 0) {
            gran = static_cast<double>(r.varint());
        } else if (f == 19 && w == 0) {
            latOff = static_cast<double>(Pb::zigzag(r.varint()));
        } else if (f == 20 && w == 0) {
            lonOff = static_cast<double>(Pb::zigzag(r.varint()));
        } else {
            r.skip(w);
        }
    }
    for (const std::string_view g : groups) decodeGroup(g, st, gran, latOff, lonOff, sink);
}

Result<bool> scanFile(const std::filesystem::path& path, Sink& sink, const std::function<void(float)>& progress) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    in.seekg(0, std::ios::end);
    const auto total = static_cast<double>(std::max<std::streamoff>(1, in.tellg()));
    in.seekg(0);
    std::string head, blob, raw;
    while (true) {
        unsigned char len[4];
        if (!in.read(reinterpret_cast<char*>(len), 4)) break;
        const u32 hlen = static_cast<u32>(len[0]) << 24 | static_cast<u32>(len[1]) << 16 | static_cast<u32>(len[2]) << 8 | len[3];
        if (hlen == 0 || hlen > 65536) return Error{"not an OSM PBF file"};
        head.resize(hlen);
        if (!in.read(head.data(), hlen)) return Error{"truncated PBF header"};
        Pb h(head);
        std::string type;
        u64 dataSize = 0;
        u32 f = 0, w = 0;
        while (h.field(f, w)) {
            if (f == 1 && w == 2) type = std::string(h.bytes());
            else if (f == 3 && w == 0) dataSize = h.varint();
            else h.skip(w);
        }
        if (dataSize == 0 || dataSize > (64u << 20)) return Error{"bad PBF blob size"};
        blob.resize(static_cast<usize>(dataSize));
        if (!in.read(blob.data(), static_cast<std::streamsize>(dataSize))) return Error{"truncated PBF blob"};
        if (type == "OSMData") {
            Pb b(blob);
            std::string_view zdata, rawData;
            u64 rawSize = 0;
            while (b.field(f, w)) {
                if (f == 1 && w == 2) rawData = b.bytes();
                else if (f == 2 && w == 0) rawSize = b.varint();
                else if (f == 3 && w == 2) zdata = b.bytes();
                else if (w == 2 && (f == 4 || f == 5 || f == 6 || f == 7)) return Error{"PBF: unsupported blob compression"};
                else b.skip(w);
            }
            if (!zdata.empty()) {
                auto inflated = inflateZlib(zdata, static_cast<usize>(rawSize));
                if (!inflated) return Error{inflated.error().message};
                raw = std::move(inflated).value();
                decodeBlock(raw, sink);
            } else {
                decodeBlock(rawData, sink);
            }
        }
        if (progress) progress(static_cast<float>(static_cast<double>(in.tellg()) / total));
    }
    return true;
}

bool oneOf(std::string_view v, std::initializer_list<std::string_view> set) {
    for (const auto s : set) {
        if (v == s) return true;
    }
    return false;
}

struct Tags {
    std::vector<std::pair<std::string, std::string>> list;
    [[nodiscard]] std::string_view get(std::string_view k) const noexcept {
        for (const auto& [a, b] : list) {
            if (a == k) return b;
        }
        return {};
    }
    [[nodiscard]] bool has(std::string_view k) const noexcept { return !get(k).empty(); }
};

Tags makeTags(Kv kv, const Strings& st) {
    Tags t;
    for (usize i = 0; i + 1 < kv.size(); i += 2) t.list.emplace_back(std::string(st.at(kv[i])), std::string(st.at(kv[i + 1])));
    return t;
}

bool nodeWanted(const Tags& t, bool inArea, bool inStations) {
    if (t.list.empty()) return false;
    const auto railway = t.get("railway");
    if (inStations && oneOf(railway, {"station", "halt"})) return true;
    if (!inArea) return false;
    if (oneOf(railway, {"switch", "buffer_stop", "signal", "level_crossing", "crossing", "railway_crossing", "derail", "milestone"})) return true;
    if (t.has("landuse") || t.has("leisure") || t.has("man_made") || t.has("power")) return true;
    if (oneOf(t.get("natural"), {"tree", "wood", "water", "wetland", "beach"})) return true;
    if (t.get("highway") == "street_lamp") return true;
    return false;
}

bool wayWanted(const Tags& t) {
    if (t.list.empty()) return false;
    if (oneOf(t.get("railway"), {"rail", "platform"})) return true;
    if (t.get("public_transport") == "platform" && t.get("train") == "yes") return true;
    if (t.has("building") || t.has("highway") || t.has("landuse") || t.has("leisure") || t.has("man_made") || t.has("power")) return true;
    if (oneOf(t.get("natural"), {"wood", "water", "wetland", "beach"})) return true;
    if (oneOf(t.get("barrier"), {"fence", "wall", "hedge"})) return true;
    return false;
}

bool relationWanted(const Tags& t) {
    if (t.list.empty()) return false;
    if (t.get("railway") == "platform") return true;
    if (t.has("landuse") || t.has("leisure") || (t.get("type") == "multipolygon" && (t.has("building") || t.has("man_made")))) return true;
    return oneOf(t.get("natural"), {"wood", "water", "wetland", "beach"});
}

constexpr double kTouchMarginDeg = 0.0045;

struct Collector final : Sink {
    OsmBoxes boxes;
    GeoBox touch;
    std::unordered_map<i64, std::pair<double, double>> inTouch;
    std::vector<Element> nodes;
    std::vector<Element> ways;
    std::vector<Element> relations;
    std::unordered_set<i64> keptWays;
    std::unordered_set<i64> keptNodeIds;

    void node(i64 id, double lat, double lon, Kv kv, const Strings& st) override {
        const bool inArea = boxes.area.contains(lat, lon);
        if (touch.contains(lat, lon)) inTouch.emplace(id, std::make_pair(lat, lon));
        if (kv.empty()) return;
        const bool inStations = boxes.stations.contains(lat, lon);
        if (!inArea && !inStations) return;
        Tags t = makeTags(kv, st);
        if (!nodeWanted(t, inArea, inStations)) return;
        Element e;
        e.type = ElementType::Node;
        e.id = id;
        e.hasPos = true;
        e.lat = lat;
        e.lon = lon;
        e.tags = std::move(t.list);
        nodes.push_back(std::move(e));
        keptNodeIds.insert(id);
    }

    void way(i64 id, Kv kv, const std::vector<i64>& refs, const Strings& st) override {
        if (kv.empty()) return;
        bool touches = false;
        for (const i64 r : refs) {
            if (inTouch.contains(r)) {
                touches = true;
                break;
            }
        }
        if (!touches) return;
        Tags t = makeTags(kv, st);
        if (!wayWanted(t)) return;
        Element e;
        e.type = ElementType::Way;
        e.id = id;
        e.tags = std::move(t.list);
        e.nodes = refs;
        ways.push_back(std::move(e));
        keptWays.insert(id);
    }

    void relation(i64 id, Kv kv, const std::vector<std::string_view>& roles, const std::vector<i64>& ids,
                  const std::vector<u64>& types, const Strings& st) override {
        if (kv.empty()) return;
        bool touches = false;
        for (usize i = 0; i < ids.size() && i < types.size(); ++i) {
            if ((types[i] == 1 && keptWays.contains(ids[i])) || (types[i] == 0 && inTouch.contains(ids[i]))) {
                touches = true;
                break;
            }
        }
        if (!touches) return;
        Tags t = makeTags(kv, st);
        if (!relationWanted(t)) return;
        Element e;
        e.type = ElementType::Relation;
        e.id = id;
        e.tags = std::move(t.list);
        e.hasMembers = true;
        for (usize i = 0; i < ids.size() && i < types.size() && i < roles.size(); ++i) {
            Member m;
            m.type = types[i] == 0 ? ElementType::Node : types[i] == 1 ? ElementType::Way : ElementType::Relation;
            m.ref = ids[i];
            m.role = std::string(roles[i]);
            e.members.push_back(std::move(m));
        }
        relations.push_back(std::move(e));
    }
};

struct WayFetch final : Sink {
    std::unordered_set<i64> wanted;
    std::vector<Element> found;
    void node(i64, double, double, Kv, const Strings&) override {}
    void way(i64 id, Kv kv, const std::vector<i64>& refs, const Strings& st) override {
        if (!wanted.contains(id)) return;
        Element e;
        e.type = ElementType::Way;
        e.id = id;
        e.tags = makeTags(kv, st).list;
        e.nodes = refs;
        found.push_back(std::move(e));
    }
    void relation(i64, Kv, const std::vector<std::string_view>&, const std::vector<i64>&, const std::vector<u64>&, const Strings&) override {}
};

struct NodeFetch final : Sink {
    std::unordered_set<i64> wanted;
    std::vector<Element> found;
    void node(i64 id, double lat, double lon, Kv, const Strings&) override {
        if (!wanted.contains(id)) return;
        Element e;
        e.type = ElementType::Node;
        e.id = id;
        e.hasPos = true;
        e.lat = lat;
        e.lon = lon;
        found.push_back(std::move(e));
    }
    void way(i64, Kv, const std::vector<i64>&, const Strings&) override {}
    void relation(i64, Kv, const std::vector<std::string_view>&, const std::vector<i64>&, const std::vector<u64>&, const Strings&) override {}
};

} // namespace

Result<OsmData> readPbf(const std::filesystem::path& path, const OsmBoxes& boxes, const std::function<void(float)>& progress) {
    Collector c;
    c.boxes = boxes;
    c.touch = {boxes.area.south - kTouchMarginDeg, boxes.area.west - kTouchMarginDeg * 1.6, boxes.area.north + kTouchMarginDeg,
               boxes.area.east + kTouchMarginDeg * 1.6};
    const auto stage = [&](float from, float to) {
        return [&progress, from, to](float v) {
            if (progress) progress(from + (to - from) * v);
        };
    };
    if (auto r = scanFile(path, c, stage(0.f, 0.6f)); !r) return Error{r.error().message};

    WayFetch wf;
    for (const Element& rel : c.relations) {
        for (const Member& m : rel.members) {
            if (m.type == ElementType::Way && !c.keptWays.contains(m.ref)) wf.wanted.insert(m.ref);
        }
    }
    if (!wf.wanted.empty()) {
        if (auto r = scanFile(path, wf, stage(0.6f, 0.8f)); !r) return Error{r.error().message};
        for (Element& w : wf.found) {
            c.keptWays.insert(w.id);
            c.ways.push_back(std::move(w));
        }
    }

    NodeFetch nf;
    for (const Element& w : c.ways) {
        for (const i64 n : w.nodes) {
            const auto it = c.inTouch.find(n);
            if (it != c.inTouch.end()) {
                if (!c.keptNodeIds.contains(n)) {
                    Element e;
                    e.type = ElementType::Node;
                    e.id = n;
                    e.hasPos = true;
                    e.lat = it->second.first;
                    e.lon = it->second.second;
                    c.nodes.push_back(std::move(e));
                    c.keptNodeIds.insert(n);
                }
            } else if (!c.keptNodeIds.contains(n)) {
                nf.wanted.insert(n);
            }
        }
    }
    for (const Element& rel : c.relations) {
        for (const Member& m : rel.members) {
            if (m.type != ElementType::Node || c.keptNodeIds.contains(m.ref)) continue;
            const auto it = c.inTouch.find(m.ref);
            if (it != c.inTouch.end()) {
                Element e;
                e.type = ElementType::Node;
                e.id = m.ref;
                e.hasPos = true;
                e.lat = it->second.first;
                e.lon = it->second.second;
                c.nodes.push_back(std::move(e));
                c.keptNodeIds.insert(m.ref);
            }
        }
    }
    if (!nf.wanted.empty()) {
        if (auto r = scanFile(path, nf, stage(0.8f, 1.f)); !r) return Error{r.error().message};
        for (Element& n : nf.found) c.nodes.push_back(std::move(n));
    }

    OsmData out;
    out.elements.reserve(c.nodes.size() + c.ways.size() + c.relations.size());
    for (Element& e : c.nodes) out.elements.push_back(std::move(e));
    for (Element& e : c.ways) out.elements.push_back(std::move(e));
    for (Element& e : c.relations) out.elements.push_back(std::move(e));
    mergeElements(out);
    if (progress) progress(1.f);
    return out;
}

std::string formatOverpassJson(const OsmData& data) {
    const auto esc = [](std::string& o, std::string_view v) {
        o += '"';
        for (const char c : v) {
            if (c == '"' || c == '\\') {
                o += '\\';
                o += c;
            } else if (static_cast<unsigned char>(c) < 0x20) {
                o += std::format("\\u{:04x}", static_cast<unsigned>(c));
            } else {
                o += c;
            }
        }
        o += '"';
    };
    std::string o = "{\"version\":0.6,\"generator\":\"785 pbf\",\"elements\":[";
    bool first = true;
    for (const Element& e : data.elements) {
        if (!first) o += ',';
        first = false;
        o += std::format("{{\"type\":\"{}\",\"id\":{}", e.type == ElementType::Node ? "node" : e.type == ElementType::Way ? "way" : "relation", e.id);
        if (e.hasPos) o += std::format(",\"lat\":{:.7f},\"lon\":{:.7f}", e.lat, e.lon);
        if (e.type == ElementType::Way) {
            o += ",\"nodes\":[";
            for (usize i = 0; i < e.nodes.size(); ++i) o += (i ? "," : "") + std::to_string(e.nodes[i]);
            o += ']';
        }
        if (e.hasMembers) {
            o += ",\"members\":[";
            for (usize i = 0; i < e.members.size(); ++i) {
                const Member& m = e.members[i];
                o += std::format("{}{{\"type\":\"{}\",\"ref\":{},\"role\":", i ? "," : "",
                                 m.type == ElementType::Node ? "node" : m.type == ElementType::Way ? "way" : "relation", m.ref);
                esc(o, m.role);
                o += '}';
            }
            o += ']';
        }
        if (!e.tags.empty()) {
            o += ",\"tags\":{";
            for (usize i = 0; i < e.tags.size(); ++i) {
                if (i) o += ',';
                esc(o, e.tags[i].first);
                o += ':';
                esc(o, e.tags[i].second);
            }
            o += '}';
        }
        o += '}';
    }
    o += "]}";
    return o;
}

} // namespace te::osm
