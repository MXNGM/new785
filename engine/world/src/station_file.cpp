#include "te/world/station_file.hpp"

#include "te/rail/curve_builders.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <sstream>

namespace te::world {

Result<StationFile> parseStationFile(std::string_view text) {
    using namespace te::rail;
    std::istringstream in{std::string(text)};
    StationFile out;
    std::string line;
    int lineNo = 0;
    std::size_t segments = 0;
    std::vector<EndRef> bufferStops;
    double gauge = kGauge1435;
    auto endRef = [&](std::istringstream& ss, EndRef& e) {
        long long seg = -1;
        int end = -1;
        ss >> seg >> end;
        if (!ss || seg < 0 || static_cast<std::size_t>(seg) >= segments || (end != 0 && end != 1)) return false;
        e = {static_cast<SegmentId>(seg), end == 0 ? End::Start : End::Finish};
        return true;
    };
    auto readPoints = [](std::istringstream& ss, std::vector<Point2>& points, usize minPoints) {
        std::vector<double> v;
        for (double x; ss >> x;) v.push_back(x);
        if (!ss.eof() || v.size() % 2 != 0) return false;
        for (usize i = 0; i + 1 < v.size(); i += 2) points.push_back({v[i], v[i + 1]});
        if (minPoints >= 3 && points.size() > 3 && points.front().x == points.back().x && points.front().z == points.back().z) points.pop_back();
        return points.size() >= minPoints;
    };
    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream ss(line);
        std::string kind;
        if (!(ss >> kind) || kind[0] == '#') continue;
        bool ok = true;
        if (kind == "s") {
            std::vector<double> v;
            for (double x; ss >> x;) v.push_back(x);
            ok = v.size() == 8 || v.size() == 12;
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
            ss >> gauge;
            ok = ss && gauge > 0.3 && gauge < 2.0;
        } else if (kind == "station") {
            ss >> out.name;
            for (char& c : out.name) c = c == '_' ? ' ' : c;
        } else if (kind == "j") {
            EndRef a, b;
            ok = endRef(ss, a) && endRef(ss, b);
            if (ok) out.net.connect(a, b);
        } else if (kind == "w") {
            int number = 0;
            ss >> number;
            EndRef c, s, d;
            ok = ss && endRef(ss, c) && endRef(ss, s) && endRef(ss, d);
            if (ok) {
                const NodeId id = out.net.addSwitch(c, s, d);
                out.net.setSwitchNumber(id, static_cast<u16>(number));
            }
        } else if (kind == "start") {
            long long seg = -1;
            int dir = 1;
            ss >> seg >> out.start.s >> dir;
            ok = ss && seg >= 0 && static_cast<std::size_t>(seg) < segments;
            if (ok) {
                out.start.segment = static_cast<SegmentId>(seg);
                out.start.direction = static_cast<i8>(dir < 0 ? -1 : 1);
            }
        } else if (kind == "p") {
            PlatformPiece p;
            ss >> p.x0 >> p.z0 >> p.x1 >> p.z1 >> p.width;
            ok = ss && p.width > 0.0;
            double h = 0.0;
            if (ok && (ss >> h)) {
                ok = h > 0.0 && h < 2.0;
                p.height = h;
            }
            if (ok) out.platforms.push_back(p);
        } else if (kind == "t") {
            long long seg = -1;
            std::string track;
            ss >> seg >> track;
            ok = ss && seg >= 0 && static_cast<std::size_t>(seg) < segments;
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
            ss >> r.width;
            ok = ss && r.width > 0.0 && readPoints(ss, r.points, 2);
            if (ok) out.scenery.roads.push_back(std::move(r));
        } else if (kind == "bld") {
            Building b;
            ss >> b.height;
            ok = ss && b.height > 0.0 && readPoints(ss, b.points, 3);
            if (ok) out.scenery.buildings.push_back(std::move(b));
        } else if (kind == "house") {
            Building b;
            ss >> b.height >> b.roof;
            ok = ss && b.height > 0.0 && b.roof > 0.0 && readPoints(ss, b.points, 3);
            if (ok) out.scenery.buildings.push_back(std::move(b));
        } else if (kind == "fence") {
            Fence f;
            ss >> f.kind;
            ok = ss && f.kind >= 0 && f.kind < kFenceKinds && readPoints(ss, f.points, 2);
            if (ok) out.scenery.fences.push_back(std::move(f));
        } else if (kind == "veg") {
            VegetationZone z;
            ss >> z.density;
            ok = ss && z.density >= 0.0 && z.density <= kMaxVegetationDensity && readPoints(ss, z.points, 3);
            if (ok) out.scenery.zones.push_back(std::move(z));
        } else if (kind == "prop") {
            Prop p;
            double yawDeg = 0.0;
            ss >> p.model >> p.x >> p.z >> yawDeg;
            p.yaw = yawDeg * 0.017453292519943295;
            ok = static_cast<bool>(ss) && !p.model.empty();
            if (ok) out.scenery.props.push_back(std::move(p));
        } else if (kind == "gp") {
            int material = 0, z = 0, x = 0, count = 0;
            ss >> material >> z >> x >> count;
            ok = ss && material >= 1 && material <= kPaintMaterials && count > 0 && count <= 65536 && z >= -32768 && z <= 32767 &&
                 x >= -32768 && x + count - 1 <= 32767;
            for (int i = 0; ok && i < count; ++i) {
                out.scenery.paint.push_back({static_cast<i16>(x + i), static_cast<i16>(z), static_cast<u8>(material)});
            }
        } else if (kind == "tree") {
            int variant = -1;
            ss >> variant;
            std::vector<Point2> points;
            ok = ss && variant >= 0 && variant < kTreeVariants && readPoints(ss, points, 1);
            for (usize i = 0; ok && i < points.size(); ++i) {
                out.scenery.trees.push_back({points[i].x, points[i].z, static_cast<u8>(variant)});
            }
        } else if (kind == "c") {
            Connector c;
            ss >> c.tracks >> c.name;
            ok = ss && (c.tracks == 1 || c.tracks == 2);
            for (char& ch : c.name) ch = ch == '_' ? ' ' : ch;
            for (int t = 0; ok && t < c.tracks; ++t) ok = endRef(ss, c.ends[static_cast<usize>(t)]);
            std::string extra;
            if (ok && (ss >> extra)) ok = false;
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
    std::stringstream ss;
    ss << in.rdbuf();
    auto r = parseStationFile(ss.str());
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
        out += b.roof > 0.0 ? std::format("house {:.2f} {:.2f}", b.height, b.roof) : std::format("bld {:.2f}", b.height);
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
        out += std::format("prop {} {:.2f} {:.2f} {:.1f}\n", p.model, p.x, p.z, p.yaw * 57.29577951308232);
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
