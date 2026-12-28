#include "te/world/station_file.hpp"

#include "te/rail/curve_builders.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <fstream>
#include <sstream>

namespace te::world {

namespace {

struct Tokens {
    std::string_view rest;
    void skip() {
        while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t' || rest.front() == '\r')) rest.remove_prefix(1);
    }
    bool word(std::string_view& w) {
        skip();
        if (rest.empty()) return false;
        std::size_t n = 0;
        while (n < rest.size() && rest[n] != ' ' && rest[n] != '\t' && rest[n] != '\r') ++n;
        w = rest.substr(0, n);
        rest.remove_prefix(n);
        return true;
    }
    bool word(std::string& w) {
        std::string_view v;
        if (!word(v)) return false;
        w.assign(v);
        return true;
    }
    template <class T> bool num(T& value) {
        skip();
        if (rest.empty()) return false;
        const char* first = rest.data();
        const char* last = first + rest.size();
        if (*first == '+') ++first;
        const auto r = std::from_chars(first, last, value);
        if (r.ec != std::errc{} || (r.ptr < last && *r.ptr != ' ' && *r.ptr != '\t' && *r.ptr != '\r')) return false;
        rest.remove_prefix(static_cast<std::size_t>(r.ptr - rest.data()));
        return true;
    }
    bool atEnd() {
        skip();
        return rest.empty();
    }
};

} // namespace

Result<StationFile> parseStationFile(std::string_view text) {
    using namespace te::rail;
    StationFile out;
    int lineNo = 0;
    std::size_t segments = 0;
    std::vector<EndRef> bufferStops;
    double gauge = kGauge1435;
    auto endRef = [&](Tokens& ss, EndRef& e) {
        long long seg = -1;
        int end = -1;
        if (!ss.num(seg) || !ss.num(end) || seg < 0 || static_cast<std::size_t>(seg) >= segments || (end != 0 && end != 1)) return false;
        e = {static_cast<SegmentId>(seg), end == 0 ? End::Start : End::Finish};
        return true;
    };
    std::vector<double> v;
    auto readNums = [&](Tokens& ss) {
        v.clear();
        for (double x; ss.num(x);) v.push_back(x);
        return ss.atEnd();
    };
    auto readPoints = [&](Tokens& ss, std::vector<Point2>& points, usize minPoints) {
        if (!readNums(ss) || v.size() % 2 != 0) return false;
        points.reserve(v.size() / 2);
        for (usize i = 0; i + 1 < v.size(); i += 2) points.push_back({v[i], v[i + 1]});
        if (minPoints >= 3 && points.size() > 3 && points.front().x == points.back().x && points.front().z == points.back().z) points.pop_back();
        return points.size() >= minPoints;
    };
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        Tokens ss{text.substr(0, nl)};
        text.remove_prefix(nl == std::string_view::npos ? text.size() : nl + 1);
        ++lineNo;
        std::string_view kind;
        if (!ss.word(kind) || kind[0] == '#') continue;
        std::string_view buildingClass;
        if (const auto dot = kind.find('.'); dot != std::string_view::npos && (kind.substr(0, dot) == "bld" || kind.substr(0, dot) == "house")) {
            buildingClass = kind.substr(dot + 1);
            kind = kind.substr(0, dot);
        }
        bool ok = true;
        if (kind == "s") {
            ok = readNums(ss) && (v.size() == 8 || v.size() == 12);
            if (ok) {
                glm::dvec3 p[4];
                for (int i = 0; i < 4; ++i) {
                    p[i] = v.size() == 8 ? glm::dvec3(v[i * 2], kRailHeadHeight, v[i * 2 + 1])
                                         : glm::dvec3(v[i * 3], v[i * 3 + 1], v[i * 3 + 2]);
                }
                out.net.addSegment(CubicCurve(p[0], p[1], p[2], p[3]), gauge);
                ++segments;
            }
        } else if (kind == "gauge") {
            ok = ss.num(gauge) && gauge > 0.3 && gauge < 2.0;
        } else if (kind == "station") {
            ss.word(out.name);
            for (char& c : out.name) c = c == '_' ? ' ' : c;
        } else if (kind == "j") {
            EndRef a, b;
            ok = endRef(ss, a) && endRef(ss, b);
            if (ok) out.net.connect(a, b);
        } else if (kind == "w") {
            int number = 0;
            EndRef c, s, d;
            ok = ss.num(number) && endRef(ss, c) && endRef(ss, s) && endRef(ss, d);
            if (ok) {
                const NodeId id = out.net.addSwitch(c, s, d);
                out.net.setSwitchNumber(id, static_cast<u16>(number));
            }
        } else if (kind == "start") {
            long long seg = -1;
            int dir = 1;
            ok = ss.num(seg) && ss.num(out.start.s) && ss.num(dir) && seg >= 0 && static_cast<std::size_t>(seg) < segments;
            if (ok) {
                out.start.segment = static_cast<SegmentId>(seg);
                out.start.direction = static_cast<i8>(dir < 0 ? -1 : 1);
            }
        } else if (kind == "p") {
            PlatformPiece p;
            ok = ss.num(p.x0) && ss.num(p.z0) && ss.num(p.x1) && ss.num(p.z1) && ss.num(p.width) && p.width > 0.0;
            double h = 0.0;
            if (ok && ss.num(h)) {
                ok = h > 0.0 && h < 2.0;
                p.height = h;
            }
            if (ok) out.platforms.push_back(p);
        } else if (kind == "t") {
            long long seg = -1;
            std::string track;
            ok = ss.num(seg) && ss.word(track) && seg >= 0 && static_cast<std::size_t>(seg) < segments;
            if (ok) {
                unsigned number = 0;
                for (const char c : track) {
                    if (c < '0' || c > '9' || number > 6553) break;
                    number = number * 10 + static_cast<unsigned>(c - '0');
                }
                if (number > 0) out.net.setSegmentNumber(static_cast<SegmentId>(seg), static_cast<u16>(number));
            }
        } else if (kind == "b") {
            EndRef e;
            ok = endRef(ss, e);
            if (ok) bufferStops.push_back(e);
        } else if (kind == "ground") {
            GroundPolygon g;
            ok = readPoints(ss, g.points, 3);
            if (ok) out.scenery.ground.push_back(std::move(g));
        } else if (kind == "road") {
            Road r;
            ok = ss.num(r.width) && r.width > 0.0 && readPoints(ss, r.points, 2);
            if (ok) out.scenery.roads.push_back(std::move(r));
        } else if (kind == "bld") {
            Building b;
            ok = ss.num(b.height) && b.height > 0.0 && readPoints(ss, b.points, 3);
            b.cls = std::string(buildingClass);
            if (ok) out.scenery.buildings.push_back(std::move(b));
        } else if (kind == "house") {
            Building b;
            ok = ss.num(b.height) && ss.num(b.roof) && b.height > 0.0 && b.roof > 0.0 && readPoints(ss, b.points, 3);
            b.cls = std::string(buildingClass);
            if (ok) out.scenery.buildings.push_back(std::move(b));
        } else if (kind == "fence") {
            Fence f;
            ok = ss.num(f.kind) && f.kind >= 0 && f.kind < kFenceKinds && readPoints(ss, f.points, 2);
            if (ok) out.scenery.fences.push_back(std::move(f));
        } else if (kind == "veg") {
            VegetationZone z;
            ok = ss.num(z.density) && z.density >= 0.0 && z.density <= kMaxVegetationDensity && readPoints(ss, z.points, 3);
            if (ok) out.scenery.zones.push_back(std::move(z));
        } else if (kind == "prop") {
            Prop p;
            double yawDeg = 0.0;
            ok = ss.word(p.model) && ss.num(p.x) && ss.num(p.z) && ss.num(yawDeg) && !p.model.empty();
            p.yaw = yawDeg * 0.017453292519943295;
            if (ok && !ss.atEnd()) ok = ss.num(p.height) && ss.num(p.diameter) && p.height >= 0.0 && p.diameter >= 0.0;
            if (ok && !ss.atEnd()) ok = ss.num(p.elevation) && p.elevation >= 0.0;
            if (ok) out.scenery.props.push_back(std::move(p));
        } else if (kind == "gp") {
            int material = 0, z = 0, x = 0, count = 0;
            ok = ss.num(material) && ss.num(z) && ss.num(x) && ss.num(count) && material >= 1 && material <= kPaintMaterials && count > 0 && count <= 65536 && z >= -32768 && z <= 32767 &&
                 x >= -32768 && x + count - 1 <= 32767;
            for (int i = 0; ok && i < count; ++i) {
                out.scenery.paint.push_back({static_cast<i16>(x + i), static_cast<i16>(z), static_cast<u8>(material)});
            }
        } else if (kind == "sb") {
            SignalBox b;
            ok = ss.num(b.x) && ss.num(b.z) && ss.num(b.top) && ss.word(b.name) && !b.name.empty() && b.top > 0.0 && b.top < 60.0;
            for (char& ch : b.name) ch = ch == '_' ? ' ' : ch;
            if (ok) out.scenery.signalBoxes.push_back(std::move(b));
        } else if (kind == "hm") {
            Terrain& t = out.scenery.terrain;
            ok = ss.num(t.x0) && ss.num(t.z0) && ss.num(t.cell) && ss.num(t.nx) && ss.num(t.nz) && t.cell > 0.0 && t.nx >= 2 && t.nz >= 2 &&
                 t.nx <= 2048 && t.nz <= 2048 && ss.atEnd();
            if (ok) t.h.assign(static_cast<usize>(t.nx) * static_cast<usize>(t.nz), 0.f);
        } else if (kind == "hr") {
            Terrain& t = out.scenery.terrain;
            int row = -1;
            ok = !t.h.empty() && ss.num(row) && row >= 0 && row < t.nz;
            for (int i = 0; ok && i < t.nx; ++i) {
                int cm = 0;
                ok = ss.num(cm);
                if (ok) t.h[static_cast<usize>(row) * static_cast<usize>(t.nx) + static_cast<usize>(i)] = static_cast<float>(cm) * 0.01f;
            }
        } else if (kind == "tree") {
            int variant = -1;
            std::vector<Point2> points;
            ok = ss.num(variant) && variant >= 0 && variant < kTreeVariants && readPoints(ss, points, 1);
            for (usize i = 0; ok && i < points.size(); ++i) {
                out.scenery.trees.push_back({points[i].x, points[i].z, static_cast<u8>(variant)});
            }
        } else if (kind == "c") {
            Connector c;
            ok = ss.num(c.tracks) && ss.word(c.name) && (c.tracks == 1 || c.tracks == 2);
            for (char& ch : c.name) ch = ch == '_' ? ' ' : ch;
            for (int t = 0; ok && t < c.tracks; ++t) ok = endRef(ss, c.ends[static_cast<usize>(t)]);
            if (ok && !ss.atEnd()) ok = false;
            if (ok) out.connectors.push_back(std::move(c));
        } else if (kind != "origin") {
            ok = false;
        }
        if (!ok) return Error{std::format("line {}: bad '{}' record", lineNo, kind)};
    }
    if (segments == 0) return Error{"no track"};
    for (const EndRef& e : bufferStops) out.net.setBufferStop(e, true);
    auto& paint = out.scenery.paint;
    std::stable_sort(paint.begin(), paint.end(), [](const PaintCell& a, const PaintCell& b) { return a.z != b.z ? a.z < b.z : a.x < b.x; });
    const auto kept = std::unique(paint.rbegin(), paint.rend(), [](const PaintCell& a, const PaintCell& b) { return a.x == b.x && a.z == b.z; });
    paint.erase(paint.begin(), kept.base());
    return out;
}

Result<StationFile> loadStationFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    std::string text;
    in.seekg(0, std::ios::end);
    text.resize(static_cast<std::size_t>(std::max<std::streamoff>(0, in.tellg())));
    in.seekg(0, std::ios::beg);
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    auto r = parseStationFile(text);
    if (!r) return Error{path.filename().string() + ": " + r.error().message};
    if (r.value().name.empty()) r.value().name = path.stem().string();
    return r;
}

std::string formatStationFile(const StationFile& st) {
    using namespace te::rail;
    std::string name = st.name;
    for (char& c : name) c = c == ' ' ? '_' : c;
    std::string out = "# 785 station file (te::world::saveStationFile)\n";
    if (!name.empty()) out += std::format("station {}\n", name);
    double gauge = -1.0;
    for (const TrackSegment& seg : st.net.segments()) {
        if (seg.gauge != gauge) {
            gauge = seg.gauge;
            out += std::format("gauge {:.4g}\n", gauge);
        }
        out += "s";
        for (const glm::dvec3& p : seg.curve.controlPoints()) out += std::format(" {:.4f} {:.4f} {:.4f}", p.x, p.y, p.z);
        out += '\n';
    }
    auto end = [](const EndRef& e) { return std::format("{} {}", e.segment, e.end == End::Start ? 0 : 1); };
    for (const TrackNode& n : st.net.nodes()) {
        if (n.kind == NodeKind::Joint) {
            if (n.ends[0].segment != kInvalidId && n.ends[1].segment != kInvalidId) {
                out += std::format("j {} {}\n", end(n.ends[0]), end(n.ends[1]));
            }
        } else {
            out += std::format("w {} {} {} {}\n", n.number, end(n.ends[0]), end(n.ends[1]), end(n.ends[2]));
        }
    }
    for (SegmentId i = 0; i < st.net.segments().size(); ++i) {
        const TrackSegment& seg = st.net.segment(i);
        if (seg.number != 0) out += std::format("t {} {}\n", i, seg.number);
        for (int e = 0; e < 2; ++e) {
            if (seg.bufferStop[static_cast<std::size_t>(e)]) out += std::format("b {} {}\n", i, e);
        }
    }
    if (st.start.segment != kInvalidId) out += std::format("start {} {:.3f} {}\n", st.start.segment, st.start.s, static_cast<int>(st.start.direction));
    for (const PlatformPiece& p : st.platforms) {
        out += std::format("p {:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f}\n", p.x0, p.z0, p.x1, p.z1, p.width, p.height);
    }
    for (const GroundPolygon& g : st.scenery.ground) {
        out += "ground";
        for (const Point2& p : g.points) out += std::format(" {:.2f} {:.2f}", p.x, p.z);
        out += '\n';
    }
    for (const Road& r : st.scenery.roads) {
        out += std::format("road {:.2f}", r.width);
        for (const Point2& p : r.points) out += std::format(" {:.2f} {:.2f}", p.x, p.z);
        out += '\n';
    }
    for (const Building& b : st.scenery.buildings) {
        const std::string suffix = b.cls.empty() ? std::string() : "." + b.cls;
        out += b.roof > 0.0 ? std::format("house{} {:.2f} {:.2f}", suffix, b.height, b.roof) : std::format("bld{} {:.2f}", suffix, b.height);
        for (const Point2& p : b.points) out += std::format(" {:.2f} {:.2f}", p.x, p.z);
        out += '\n';
    }
    for (int v = 0; v < kTreeVariants; ++v) {
        int onLine = 0;
        for (const Tree& t : st.scenery.trees) {
            if (t.variant != v) continue;
            if (onLine == 0) out += std::format("tree {}", v);
            out += std::format(" {:.2f} {:.2f}", t.x, t.z);
            if (++onLine == 32) {
                out += '\n';
                onLine = 0;
            }
        }
        if (onLine != 0) out += '\n';
    }
    for (const Fence& f : st.scenery.fences) {
        out += std::format("fence {}", f.kind);
        for (const Point2& p : f.points) out += std::format(" {:.2f} {:.2f}", p.x, p.z);
        out += '\n';
    }
    for (const VegetationZone& z : st.scenery.zones) {
        out += std::format("veg {:.1f}", z.density);
        for (const Point2& p : z.points) out += std::format(" {:.2f} {:.2f}", p.x, p.z);
        out += '\n';
    }
    for (usize i = 0; i < st.scenery.paint.size();) {
        const PaintCell& a = st.scenery.paint[i];
        usize n = 1;
        while (i + n < st.scenery.paint.size()) {
            const PaintCell& b = st.scenery.paint[i + n];
            if (b.z != a.z || b.material != a.material || b.x != a.x + static_cast<int>(n)) break;
            ++n;
        }
        out += std::format("gp {} {} {} {}\n", a.material, a.z, a.x, n);
        i += n;
    }
    for (const Prop& p : st.scenery.props) {
        out += std::format("prop {} {:.2f} {:.2f} {:.1f}", p.model, p.x, p.z, p.yaw * 57.29577951308232);
        if (p.height > 0.0 || p.diameter > 0.0 || p.elevation > 0.0) out += std::format(" {:.1f} {:.1f}", p.height, p.diameter);
        if (p.elevation > 0.0) out += std::format(" {:.1f}", p.elevation);
        out += '\n';
    }
    for (const SignalBox& b : st.scenery.signalBoxes) {
        std::string label = b.name;
        for (char& ch : label) ch = ch == ' ' ? '_' : ch;
        out += std::format("sb {:.2f} {:.2f} {:.1f} {}\n", b.x, b.z, b.top, label);
    }
    if (const Terrain& t = st.scenery.terrain; !t.empty()) {
        out += std::format("hm {:.1f} {:.1f} {:.2f} {} {}\n", t.x0, t.z0, t.cell, t.nx, t.nz);
        for (int k = 0; k < t.nz; ++k) {
            out += std::format("hr {}", k);
            for (int i = 0; i < t.nx; ++i) out += std::format(" {}", static_cast<int>(std::lround(t.node(i, k) * 100.0)));
            out += '\n';
        }
    }
    for (const Connector& c : st.connectors) {
        std::string cname = c.name.empty() ? std::string("-") : c.name;
        for (char& ch : cname) ch = ch == ' ' ? '_' : ch;
        out += std::format("c {} {}", c.tracks, cname);
        for (int t = 0; t < c.tracks && t < 2; ++t) out += ' ' + end(c.ends[static_cast<usize>(t)]);
        out += '\n';
    }
    return out;
}

Result<bool> saveStationFile(const std::filesystem::path& path, const StationFile& station) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return Error{"cannot write " + path.string()};
    out << formatStationFile(station);
    return true;
}

} // namespace te::world
