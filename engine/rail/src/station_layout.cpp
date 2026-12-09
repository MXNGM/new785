#include "te/rail/station_layout.hpp"

#include <algorithm>
#include <cmath>

namespace te::rail {
namespace {
glm::dvec3 flatDir(const glm::dvec3& v) { return glm::normalize(glm::dvec3(v.x, 0.0, v.z)); }

TrackPosition leaving(const TrackNetwork& track, EndRef e) {
    const double len = track.segment(e.segment).curve.length();
    return e.end == End::Start ? TrackPosition{e.segment, 0.0, 1} : TrackPosition{e.segment, len, -1};
}

glm::dvec3 pointAhead(const TrackNetwork& track, const TrackPosition& from, double d) {
    const AdvanceResult r = track.advance(from, d);
    glm::dvec3 p = track.worldPosition(r.position);
    if (r.blocked) p += track.facing(r.position) * std::abs(r.unused);
    return p;
}

double horizontal(const glm::dvec3& a, const glm::dvec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
} // namespace

double foulingSpacing(double gauge) noexcept {
    if (gauge > 1.2) return 3.5;
    return 3.5 * (gauge + 1.0) / (1.435 + 1.0);
}

std::optional<FoulingPoint> foulingPoint(const TrackNetwork& track, NodeId node) {
    if (node >= track.nodes().size() || track.node(node).kind != NodeKind::Switch) return std::nullopt;
    const TrackNode& n = track.node(node);
    const TrackPosition a = leaving(track, n.ends[1]);
    const TrackPosition b = leaving(track, n.ends[2]);
    const double spacing = foulingSpacing(track.segment(n.ends[0].segment).gauge);
    auto gap = [&](double d) {
        return horizontal(pointAhead(track, a, d), pointAhead(track, b, d));
    };
    constexpr double kStep = 0.5, kMax = 200.0;
    double lo = 0.0;
    double hi = -1.0;
    for (double d = kStep; d <= kMax; d += kStep) {
        if (gap(d) >= spacing) {
            hi = d;
            break;
        }
        lo = d;
    }
    if (hi < 0.0) return std::nullopt;
    for (int i = 0; i < 30; ++i) {
        const double mid = 0.5 * (lo + hi);
        (gap(mid) >= spacing ? hi : lo) = mid;
    }
    FoulingPoint fp;
    fp.node = node;
    fp.distance = hi;
    fp.straight = pointAhead(track, a, hi);
    fp.diverging = pointAhead(track, b, hi);
    return fp;
}

TrackLengths trackLengths(const TrackNetwork& track, const std::vector<SegmentId>& run) {
    TrackLengths out;
    if (run.empty()) return out;
    for (const SegmentId id : run) out.total += track.segment(id).curve.length();
    auto sharesNode = [&](SegmentId a, End e, SegmentId b) {
        const NodeId nid = track.segment(a).nodes[static_cast<usize>(e)];
        if (nid == kInvalidId) return false;
        const TrackNode& n = track.node(nid);
        return n.ends[0].segment == b || n.ends[1].segment == b || n.ends[2].segment == b;
    };
    EndRef front{run.front(), End::Start};
    EndRef back{run.back(), End::Finish};
    if (run.size() > 1) {
        if (sharesNode(run.front(), End::Start, run[1])) front.end = End::Finish;
        if (sharesNode(run.back(), End::Finish, run[run.size() - 2])) back.end = End::Start;
    }
    double cut = 0.0;
    for (const EndRef e : {front, back}) {
        const NodeId nid = track.segment(e.segment).nodes[static_cast<usize>(e.end)];
        if (nid == kInvalidId || track.node(nid).kind != NodeKind::Switch || track.node(nid).ends[0] == e) continue;
        if (const auto fp = foulingPoint(track, nid)) cut += fp->distance;
    }
    out.useful = std::max(0.0, out.total - cut);
    return out;
}

CrossoverPlan planCrossover(const glm::dvec3& p0, const glm::dvec3& dir, double offset, const TurnoutType& type) {
    CrossoverPlan plan;
    const glm::dvec3 d = flatDir(dir);
    const glm::dvec3 l(d.z, 0.0, -d.x);
    const bool left = offset > 0.0;
    const double y1 = type.radius * (1.0 - std::cos(type.angle));
    const double x1 = type.radius * std::sin(type.angle);
    const double gap = std::abs(offset) - 2.0 * y1;
    if (gap < -0.01) {
        plan.problem = "tracks too close for this turnout";
        return plan;
    }
    const double straight = std::max(gap, 0.0) / std::sin(type.angle);
    plan.first = turnoutBranch(p0, d, left, type);
    plan.secondPoints = p0 + d * (2.0 * x1 + straight * std::cos(type.angle)) + l * offset;
    plan.secondDir = -d;
    plan.second = turnoutBranch(plan.secondPoints, -d, left, type);
    if (straight > 0.01) {
        plan.middle = CubicCurve::straight(plan.first.position(plan.first.length()),
                                           plan.second.position(plan.second.length()));
    }
    plan.valid = true;
    return plan;
}

LadderPlan planLadder(const glm::dvec3& p0, const glm::dvec3& dir, bool left, int count, double spacing,
                      double length, const TurnoutType& type) {
    LadderPlan plan;
    if (count < 1 || count > 16) {
        plan.problem = "1 to 16 tracks";
        return plan;
    }
    const glm::dvec3 d = flatDir(dir);
    const double y1 = type.radius * (1.0 - std::cos(type.angle));
    const double sinA = std::sin(type.angle);
    auto at = [&](int k) { return (k * spacing - 2.0 * y1) / sinA; };
    if (at(1) < 2.0 || at(count) < 1.0) {
        plan.problem = "spacing too small for this turnout";
        return plan;
    }
    plan.first = turnoutBranch(p0, d, left, type);
    const glm::dvec3 start = plan.first.position(plan.first.length());
    const glm::dvec3 u = flatDir(plan.first.tangent(plan.first.length()));
    plan.diagonal = CubicCurve::straight(start, start + u * at(count));
    for (int k = 1; k <= count; ++k) {
        const glm::dvec3 p = start + u * at(k);
        const CubicCurve branch = turnoutBranch(p, u, !left, type);
        const glm::dvec3 e = branch.position(branch.length());
        plan.tracks.push_back(CubicCurve::straight(e, e + d * length));
        if (k < count) {
            plan.switchAt.push_back(at(k));
            plan.branches.push_back(branch);
        } else {
            plan.lastCurve = branch;
        }
    }
    plan.valid = true;
    return plan;
}

} // namespace te::rail
