#include "te/world/world_file.hpp"

#include "te/rail/curve_builders.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>

namespace te::world {
namespace {

constexpr double kDegToRad = 0.017453292519943295;
constexpr double kJoinTolerance = 1.0;
constexpr double kExactJoin = 0.005;
constexpr double kShiftMinLength = 10.0;

double headingOf(const glm::dvec3& v) { return std::atan2(v.z, v.x); }

glm::dvec3 endOut(const rail::TrackNetwork& net, rail::EndRef e) { return rail::outwardDirection(net.segment(e.segment), e.end); }

void placePoints(std::vector<Point2>& pts, const Placement& p) {
    for (Point2& q : pts) {
        const glm::dvec3 w = placePoint(p, {q.x, 0.0, q.z});
        q = {w.x, w.z};
    }
}

rail::EndRef shifted(rail::EndRef e, usize offset) { return {static_cast<rail::SegmentId>(e.segment + offset), e.end}; }

// Chains curve pieces from `from` to `to` (both free ends), returns an error text on failure.
std::string bridge(rail::TrackNetwork& net, rail::EndRef from, rail::EndRef to, double gauge) {
    const glm::dvec3 pa = net.endPosition(from), pb = net.endPosition(to);
    const double gap = glm::length(glm::dvec3(pa.x - pb.x, 0.0, pa.z - pb.z));
    if (gap < kJoinTolerance) {
        const rail::CubicCurve& curve = net.segment(to.segment).curve;
        if (gap > kExactJoin && curve.length() > kShiftMinLength) {
            std::array<glm::dvec3, 4> cp = curve.controlPoints();
            const glm::dvec3 delta(pa.x - pb.x, 0.0, pa.z - pb.z);
            if (to.end == rail::End::Finish) {
                cp[3] += delta;
                cp[2] += delta;
            } else {
                cp[0] += delta;
                cp[1] += delta;
            }
            net.setSegmentCurve(to.segment, rail::CubicCurve(cp[0], cp[1], cp[2], cp[3]));
        }
        net.connect(from, to);
        return {};
    }
    const rail::CurvePlan plan = rail::planConnection(pa, endOut(net, from), pb, -endOut(net, to));
    if (!plan.valid) return plan.problem ? plan.problem : "no smooth connection";
    rail::EndRef prev = from;
    for (const rail::CubicCurve& piece : plan.pieces) {
        const rail::SegmentId id = net.addSegment(piece, gauge);
        net.connect(prev, {id, rail::End::Start});
        prev = {id, rail::End::Finish};
    }
    net.connect(prev, to);
    return {};
}

} // namespace

glm::dvec3 placePoint(const Placement& place, const glm::dvec3& local) noexcept {
    const double a = place.yawDeg * kDegToRad, c = std::cos(a), s = std::sin(a);
    return {local.x * c + local.z * s + place.x, local.y, -local.x * s + local.z * c + place.z};
}

Result<World> parseWorld(std::string_view text) {
    World w;
    std::istringstream in{std::string(text)};
    std::string line;
    int lineNo = 0;
    bool versioned = false;
    while (std::getline(in, line)) {
        ++lineNo;
        if (const auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        std::istringstream ls(line);
        std::string kind;
        if (!(ls >> kind)) continue;
        if (!versioned && kind != "world") return Error{std::format("line {}: expected 'world <version>' first", lineNo)};
        bool ok = true;
        if (kind == "world") {
            int version = 0;
            ok = static_cast<bool>(ls >> version) && version == 1;
            versioned = true;
        } else if (kind == "name") {
            std::getline(ls >> std::ws, w.name);
            while (!w.name.empty() && (w.name.back() == '\r' || w.name.back() == ' ')) w.name.pop_back();
        } else if (kind == "tile") {
            WorldTile t;
            std::string x;
            ok = static_cast<bool>(ls >> t.station >> x);
            if (ok && x == "auto") {
                t.autoPlace = true;
            } else if (ok) {
                std::istringstream xs(x);
                ok = static_cast<bool>(xs >> t.place.x) && static_cast<bool>(ls >> t.place.z >> t.place.yawDeg);
            }
            if (ok) w.tiles.push_back(std::move(t));
        } else if (kind == "link") {
            WorldLink l;
            ok = static_cast<bool>(ls >> l.tileA >> l.connectorA >> l.tileB >> l.connectorB);
            if (ok) w.links.push_back(l);
        } else {
            return Error{std::format("line {}: unknown record '{}'", lineNo, kind)};
        }
        if (!ok) return Error{std::format("line {}: bad '{}' record", lineNo, kind)};
    }
    if (!versioned) return Error{"missing 'world <version>' record"};
    for (const WorldLink& l : w.links) {
        if (l.tileA >= w.tiles.size() || l.tileB >= w.tiles.size() || l.tileA == l.tileB) return Error{"link to a missing tile"};
    }
    return w;
}

std::string formatWorld(const World& world) {
    std::string out = "world 1\n";
    if (!world.name.empty()) out += "name " + world.name + "\n";
    for (const WorldTile& t : world.tiles) {
        out += t.autoPlace ? std::format("tile {} auto\n", t.station)
                           : std::format("tile {} {:.4f} {:.4f} {:.7f}\n", t.station, t.place.x, t.place.z, t.place.yawDeg);
    }
    for (const WorldLink& l : world.links) out += std::format("link {} {} {} {}\n", l.tileA, l.connectorA, l.tileB, l.connectorB);
    return out;
}

Result<World> loadWorldFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto w = parseWorld(text);
    if (!w) return Error{path.filename().string() + ": " + w.error().message};
    return w;
}

Result<bool> saveWorldFile(const std::filesystem::path& path, const World& world) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    if (!out) return Error{"cannot write " + path.string()};
    out << formatWorld(world);
    return static_cast<bool>(out);
}

void placeStation(StationFile& st, const Placement& p) {
    const double angle = p.yawDeg * kDegToRad;
    const glm::dvec3 to(p.x, 0.0, p.z);
    rail::TrackNetwork moved;
    for (const rail::TrackSegment& seg : st.net.segments()) {
        const rail::SegmentId id = moved.addSegment(rail::transformedCurve(seg.curve, glm::dvec3(0.0), to, angle), seg.gauge);
        moved.setSegmentCant(id, seg.cantStart, seg.cantEnd);
        moved.setSegmentNumber(id, seg.number);
    }
    for (const rail::TrackNode& n : st.net.nodes()) {
        if (n.ends[0].segment == rail::kInvalidId) continue;
        if (n.kind == rail::NodeKind::Switch) {
            const rail::NodeId id = moved.addSwitch(n.ends[0], n.ends[1], n.ends[2]);
            moved.setSwitch(id, n.state);
            moved.setSwitchNumber(id, n.number);
        } else if (n.ends[1].segment != rail::kInvalidId) {
            moved.connect(n.ends[0], n.ends[1]);
        }
    }
    for (rail::SegmentId id = 0; id < st.net.segments().size(); ++id) {
        for (const rail::End e : {rail::End::Start, rail::End::Finish}) {
            if (st.net.segment(id).bufferStop[static_cast<usize>(e)]) moved.setBufferStop({id, e}, true);
        }
    }
    st.net = std::move(moved);
    for (PlatformPiece& pp : st.platforms) {
        const glm::dvec3 a = placePoint(p, {pp.x0, 0.0, pp.z0}), b = placePoint(p, {pp.x1, 0.0, pp.z1});
        pp.x0 = a.x;
        pp.z0 = a.z;
        pp.x1 = b.x;
        pp.z1 = b.z;
    }
    Scenery& sc = st.scenery;
    for (GroundPolygon& g : sc.ground) placePoints(g.points, p);
    for (Road& r : sc.roads) placePoints(r.points, p);
    for (Building& b : sc.buildings) placePoints(b.points, p);
    for (Fence& f : sc.fences) placePoints(f.points, p);
    for (VegetationZone& z : sc.zones) placePoints(z.points, p);
    for (Tree& t : sc.trees) {
        const glm::dvec3 w = placePoint(p, {t.x, 0.0, t.z});
        t.x = w.x;
        t.z = w.z;
    }
    for (Prop& pr : sc.props) {
        const glm::dvec3 w = placePoint(p, {pr.x, 0.0, pr.z});
        pr.x = w.x;
        pr.z = w.z;
        pr.yaw += angle;
    }
    for (PaintCell& c : sc.paint) {
        const glm::dvec3 w = placePoint(p, {c.x + 0.5, 0.0, c.z + 0.5});
        c.x = static_cast<i16>(std::floor(w.x));
        c.z = static_cast<i16>(std::floor(w.z));
    }
    std::sort(sc.paint.begin(), sc.paint.end(), [](const PaintCell& a, const PaintCell& b) { return a.z != b.z ? a.z < b.z : a.x < b.x; });
    sc.paint.erase(std::unique(sc.paint.begin(), sc.paint.end(), [](const PaintCell& a, const PaintCell& b) { return a.x == b.x && a.z == b.z; }),
                   sc.paint.end());
}

Result<Placement> snapPlacement(const StationFile& a, usize ca, const StationFile& b, usize cb) {
    if (ca >= a.connectors.size() || cb >= b.connectors.size()) return Error{"no such connector"};
    const Connector& A = a.connectors[ca];
    const Connector& B = b.connectors[cb];
    if (A.tracks < 1 || A.tracks > 2 || B.tracks < 1 || B.tracks > 2) return Error{"connector must have 1 or 2 tracks"};
    const glm::dvec3 outA = endOut(a.net, A.ends[0]);
    const glm::dvec3 outB = endOut(b.net, B.ends[0]);
    Placement p;
    p.yawDeg = (headingOf(outB) - headingOf(-outA)) / kDegToRad;
    glm::dvec3 target;
    glm::dvec3 local;
    if (A.tracks == B.tracks) {
        target = a.net.endPosition(A.ends[0]);
        local = b.net.endPosition(B.ends[static_cast<usize>(B.tracks - 1)]);
    } else if (A.tracks == 2) {
        target = a.net.endPosition(A.ends[1]) + outA * kTransitionGap;
        local = b.net.endPosition(B.ends[0]);
    } else {
        target = a.net.endPosition(A.ends[0]) + outA * kTransitionGap;
        local = b.net.endPosition(B.ends[1]);
    }
    const glm::dvec3 turned = placePoint(p, local);
    p.x = target.x - turned.x;
    p.z = target.z - turned.z;
    return p;
}

Result<AssembledWorld> assembleWorld(const World& world, std::vector<StationFile> stations) {
    if (stations.size() != world.tiles.size()) return Error{"one station per tile expected"};
    if (world.tiles.empty()) return Error{"the world has no tiles"};
    std::vector<Placement> places(world.tiles.size());
    std::vector<bool> placed(world.tiles.size(), false);
    for (usize t = 0; t < world.tiles.size(); ++t) {
        places[t] = world.tiles[t].place;
        placed[t] = !world.tiles[t].autoPlace || t == 0;
    }
    for (bool progress = true; progress;) {
        progress = false;
        for (const WorldLink& l : world.links) {
            if (l.tileA >= places.size() || l.tileB >= places.size() || placed[l.tileA] == placed[l.tileB]) continue;
            const usize from = placed[l.tileA] ? l.tileA : l.tileB, to = placed[l.tileA] ? l.tileB : l.tileA;
            const usize cFrom = from == l.tileA ? l.connectorA : l.connectorB, cTo = from == l.tileA ? l.connectorB : l.connectorA;
            StationFile anchor = stations[from];
            placeStation(anchor, places[from]);
            auto p = snapPlacement(anchor, cFrom, stations[to], cTo);
            if (!p) return Error{std::format("tile {} ({}): {}", to + 1, world.tiles[to].station, p.error().message)};
            places[to] = p.value();
            placed[to] = true;
            progress = true;
        }
    }
    for (usize t = 0; t < placed.size(); ++t) {
        if (!placed[t]) return Error{std::format("tile {} ({}): auto placement needs a link to a placed tile", t + 1, world.tiles[t].station)};
    }
    AssembledWorld out;
    out.places = places;
    std::vector<std::vector<Connector>> connectors(stations.size());
    std::vector<std::vector<bool>> used(stations.size());
    for (usize t = 0; t < stations.size(); ++t) {
        StationFile& st = stations[t];
        placeStation(st, places[t]);
        const usize offset = out.net.segments().size();
        for (const rail::TrackSegment& seg : st.net.segments()) {
            auto c = seg.curve.controlPoints();
            for (auto& p : c) p.y = kRailHeadHeight;
            const rail::SegmentId id = out.net.addSegment(rail::CubicCurve(c[0], c[1], c[2], c[3]), seg.gauge);
            out.net.setSegmentCant(id, seg.cantStart, seg.cantEnd);
            out.net.setSegmentNumber(id, seg.number);
        }
        for (const rail::TrackNode& n : st.net.nodes()) {
            if (n.ends[0].segment == rail::kInvalidId) continue;
            if (n.kind == rail::NodeKind::Switch) {
                const rail::NodeId id = out.net.addSwitch(shifted(n.ends[0], offset), shifted(n.ends[1], offset), shifted(n.ends[2], offset));
                out.net.setSwitch(id, n.state);
                out.net.setSwitchNumber(id, n.number);
            } else if (n.ends[1].segment != rail::kInvalidId) {
                out.net.connect(shifted(n.ends[0], offset), shifted(n.ends[1], offset));
            }
        }
        for (rail::SegmentId id = 0; id < st.net.segments().size(); ++id) {
            for (const rail::End e : {rail::End::Start, rail::End::Finish}) {
                if (st.net.segment(id).bufferStop[static_cast<usize>(e)]) out.net.setBufferStop(shifted({id, e}, offset), true);
            }
        }
        for (Connector c : st.connectors) {
            for (int i = 0; i < c.tracks; ++i) c.ends[static_cast<usize>(i)] = shifted(c.ends[static_cast<usize>(i)], offset);
            connectors[t].push_back(c);
        }
        used[t].assign(connectors[t].size(), false);
        if (t == 0 && st.start.segment != rail::kInvalidId) {
            out.start = st.start;
            out.start.segment = static_cast<rail::SegmentId>(st.start.segment + offset);
        }
        WorldTileData data;
        data.station = world.tiles[t].station;
        data.name = st.name;
        data.firstSegment = offset;
        data.segmentCount = st.net.segments().size();
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const rail::TrackSegment& seg : st.net.segments()) {
            for (const glm::dvec3& cp : seg.curve.controlPoints()) {
                lo = glm::min(lo, glm::dvec2(cp.x, cp.z));
                hi = glm::max(hi, glm::dvec2(cp.x, cp.z));
            }
        }
        auto grow = [&](const std::vector<Point2>& pts) {
            for (const Point2& q : pts) {
                lo = glm::min(lo, glm::dvec2(q.x, q.z));
                hi = glm::max(hi, glm::dvec2(q.x, q.z));
            }
        };
        for (const Building& b : st.scenery.buildings) grow(b.points);
        for (const Road& r : st.scenery.roads) grow(r.points);
        for (const VegetationZone& z : st.scenery.zones) grow(z.points);
        data.lo = lo;
        data.hi = hi;
        data.platforms = st.platforms;
        out.platforms.insert(out.platforms.end(), st.platforms.begin(), st.platforms.end());
        data.scenery = std::move(st.scenery);
        out.tiles.push_back(std::move(data));
    }
    for (usize li = 0; li < world.links.size(); ++li) {
        const WorldLink& l = world.links[li];
        if (l.tileA >= connectors.size() || l.tileB >= connectors.size() || l.connectorA >= connectors[l.tileA].size() ||
            l.connectorB >= connectors[l.tileB].size())
            return Error{std::format("link {}: no such connector", li + 1)};
        if (used[l.tileA][l.connectorA] || used[l.tileB][l.connectorB]) return Error{std::format("link {}: connector used twice", li + 1)};
        used[l.tileA][l.connectorA] = used[l.tileB][l.connectorB] = true;
        const Connector& A = connectors[l.tileA][l.connectorA];
        const Connector& B = connectors[l.tileB][l.connectorB];
        const double gauge = out.net.segment(A.ends[0].segment).gauge;
        if (std::abs(out.net.segment(B.ends[0].segment).gauge - gauge) > 0.01) return Error{std::format("link {}: different gauges", li + 1)};
        if (A.tracks == B.tracks) {
            for (int i = 0; i < A.tracks; ++i) {
                const std::string err = bridge(out.net, A.ends[static_cast<usize>(i)], B.ends[static_cast<usize>(A.tracks - 1 - i)], gauge);
                if (!err.empty()) return Error{std::format("link {}: {}", li + 1, err)};
            }
            continue;
        }
        const Connector& D = A.tracks == 2 ? A : B;
        const Connector& S = A.tracks == 2 ? B : A;
        const rail::EndRef left = D.ends[0], right = D.ends[1];
        const usize firstNew = out.net.segments().size();
        if (const std::string err = bridge(out.net, right, S.ends[0], gauge); !err.empty()) return Error{std::format("link {}: {}", li + 1, err)};
        if (out.net.segments().size() == firstNew) return Error{std::format("link {}: no room for the turnout", li + 1)};
        const rail::SegmentId main = static_cast<rail::SegmentId>(firstNew);
        const rail::CubicCurve mainCurve = out.net.segment(main).curve;
        const double sp = std::min(70.0, mainCurve.length() * 0.6);
        const glm::dvec3 p0 = mainCurve.position(sp);
        const glm::dvec3 dir = -mainCurve.tangent(sp);
        const glm::dvec3 lp = out.net.endPosition(left);
        const bool toLeft = glm::dot(lp - p0, glm::dvec3(dir.z, 0.0, -dir.x)) > 0.0;
        const rail::CubicCurve branch = rail::turnoutBranch(p0, dir, toLeft, rail::standardTurnout(gauge));
        out.net.insertSwitch(main, sp, true, branch);
        const rail::SegmentId b = static_cast<rail::SegmentId>(out.net.segments().size() - 1);
        if (const std::string err = bridge(out.net, {b, rail::End::Finish}, left, gauge); !err.empty())
            return Error{std::format("link {}: {}", li + 1, err)};
    }
    for (usize t = 0; t < connectors.size(); ++t) {
        for (usize c = 0; c < connectors[t].size(); ++c) {
            if (!used[t][c]) out.openConnectors.push_back(connectors[t][c]);
        }
    }
    return out;
}

} // namespace te::world
