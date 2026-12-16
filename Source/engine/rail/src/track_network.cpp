#include "te/rail/track_network.hpp"

#include "te/core/assert.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace te::rail {
namespace {
constexpr int kMaxHops = 256;

} // namespace

glm::dvec3 outwardDirection(const TrackSegment& seg, End e) {
    return e == End::Finish ? seg.curve.tangent(seg.curve.length()) : -seg.curve.tangent(0.0);
}

SegmentId TrackNetwork::addSegment(const CubicCurve& curve, double gauge) {
    ++m_revision;
    m_segments.push_back({curve, gauge, 0.0, 0.0, {kInvalidId, kInvalidId}, 0, {false, false}});
    return static_cast<SegmentId>(m_segments.size() - 1);
}

void TrackNetwork::attach(EndRef e, NodeId node) {
    TE_ASSERT(e.segment < m_segments.size());
    NodeId& slot = m_segments[e.segment].nodes[static_cast<usize>(e.end)];
    TE_ASSERT_MSG(slot == kInvalidId, "segment end already connected");
    slot = node;
    m_segments[e.segment].bufferStop[static_cast<usize>(e.end)] = false;
}

NodeId TrackNetwork::connect(EndRef a, EndRef b) {
    ++m_revision;
    const auto id = static_cast<NodeId>(m_nodes.size());
    TrackNode n;
    n.kind = NodeKind::Joint;
    n.ends = {a, b, EndRef{}};
    m_nodes.push_back(n);
    attach(a, id);
    attach(b, id);
    return id;
}

NodeId TrackNetwork::addSwitch(EndRef common, EndRef straight, EndRef diverging) {
    ++m_revision;
    const auto id = static_cast<NodeId>(m_nodes.size());
    TrackNode n;
    n.kind = NodeKind::Switch;
    n.ends = {common, straight, diverging};
    m_nodes.push_back(n);
    attach(common, id);
    attach(straight, id);
    attach(diverging, id);
    return id;
}

void TrackNetwork::setSwitchNumber(NodeId node, u16 number) {
    if (node < m_nodes.size()) m_nodes[node].number = number;
}

std::optional<double> TrackNetwork::distanceTo(const TrackPosition& from, const TrackPosition& to,
                                               double maxDistance) const {
    if (from.segment >= m_segments.size() || to.segment >= m_segments.size()) return std::nullopt;
    TrackPosition pos = from;
    double travelled = 0.0;
    for (int guard = 0; guard < 4096; ++guard) {
        const double len = m_segments[pos.segment].curve.length();
        if (pos.segment == to.segment) {
            const double delta = (to.s - pos.s) * pos.direction;
            if (delta >= -1e-9) {
                return travelled + delta <= maxDistance ? std::optional<double>(travelled + std::max(delta, 0.0))
                                                        : std::nullopt;
            }
        }
        const double toEnd = pos.direction > 0 ? len - pos.s : pos.s;
        if (travelled + toEnd > maxDistance) return std::nullopt;
        constexpr double kStep = 1e-6;
        const AdvanceResult r = advance(pos, toEnd + kStep);
        if (r.blocked) return std::nullopt;
        travelled += toEnd + kStep;
        pos = r.position;
    }
    return std::nullopt;
}

u16 TrackNetwork::nextSwitchNumber() const noexcept {
    u16 n = 0;
    for (const TrackNode& node : m_nodes) n = std::max(n, node.number);
    return static_cast<u16>(n + 1);
}

void TrackNetwork::setSwitch(NodeId node, SwitchState state) {
    if (node < m_nodes.size() && m_nodes[node].kind == NodeKind::Switch) {
        if (m_nodes[node].state != state) {
            m_nodes[node].state = state;
            ++m_revision;
        }
    }
}

void TrackNetwork::clear() {
    m_segments.clear();
    m_nodes.clear();
    ++m_revision;
}

void TrackNetwork::retarget(NodeId node, EndRef from, EndRef to) {
    for (EndRef& e : m_nodes[node].ends) {
        if (e == from) e = to;
    }
}

void TrackNetwork::removeSegment(SegmentId id) {
    if (id >= m_segments.size()) return;
    ++m_revision;
    std::vector<bool> nodeDead(m_nodes.size(), false);
    auto detach = [&](EndRef e) { m_segments[e.segment].nodes[static_cast<usize>(e.end)] = kInvalidId; };
    for (End end : {End::Start, End::Finish}) {
        const NodeId nid = m_segments[id].nodes[static_cast<usize>(end)];
        if (nid == kInvalidId || nodeDead[nid]) continue;
        TrackNode& n = m_nodes[nid];
        const EndRef self{id, end};
        if (n.kind == NodeKind::Switch && !(n.ends[0] == self) && n.ends[0].segment != id) {
            // Lost a branch: keep common + the other branch as a plain joint.
            const EndRef other = n.ends[1] == self ? n.ends[2] : n.ends[1];
            n = TrackNode{NodeKind::Joint, {n.ends[0], other, EndRef{}}, SwitchState::Straight};
            if (other.segment == id) { // both branches were this segment (degenerate)
                nodeDead[nid] = true;
                detach(n.ends[0]);
            }
            continue;
        }
        nodeDead[nid] = true;
        const int count = n.kind == NodeKind::Joint ? 2 : 3;
        for (int i = 0; i < count; ++i) {
            if (n.ends[static_cast<usize>(i)].segment != id) detach(n.ends[static_cast<usize>(i)]);
        }
    }
    // Compact: renumber segments and nodes.
    std::vector<SegmentId> segMap(m_segments.size(), kInvalidId);
    std::vector<TrackSegment> segs;
    for (SegmentId i = 0; i < m_segments.size(); ++i) {
        if (i == id) continue;
        segMap[i] = static_cast<SegmentId>(segs.size());
        segs.push_back(m_segments[i]);
    }
    std::vector<NodeId> nodeMap(m_nodes.size(), kInvalidId);
    std::vector<TrackNode> nodes;
    for (NodeId i = 0; i < m_nodes.size(); ++i) {
        if (nodeDead[i]) continue;
        nodeMap[i] = static_cast<NodeId>(nodes.size());
        TrackNode n = m_nodes[i];
        for (EndRef& e : n.ends) {
            if (e.segment != kInvalidId) e.segment = segMap[e.segment];
        }
        nodes.push_back(n);
    }
    for (TrackSegment& seg : segs) {
        for (NodeId& nid : seg.nodes) {
            if (nid != kInvalidId) nid = nodeMap[nid];
        }
    }
    m_segments = std::move(segs);
    m_nodes = std::move(nodes);
}

void TrackNetwork::setSegmentCurve(SegmentId id, const CubicCurve& curve) {
    TE_ASSERT(id < m_segments.size());
    ++m_revision;
    m_segments[id].curve = curve;
}

void TrackNetwork::setSegmentCant(SegmentId id, double start, double end) {
    TE_ASSERT(id < m_segments.size());
    ++m_revision;
    m_segments[id].cantStart = start;
    m_segments[id].cantEnd = end;
}

void TrackNetwork::setSegmentNumber(SegmentId id, u16 number) {
    TE_ASSERT(id < m_segments.size());
    ++m_revision;
    m_segments[id].number = number;
}

void TrackNetwork::setBufferStop(EndRef e, bool on) {
    TE_ASSERT(e.segment < m_segments.size());
    if (on && m_segments[e.segment].nodes[static_cast<usize>(e.end)] != kInvalidId) return;
    ++m_revision;
    m_segments[e.segment].bufferStop[static_cast<usize>(e.end)] = on;
}

std::vector<SegmentId> TrackNetwork::trackRun(SegmentId id) const {
    std::vector<SegmentId> run;
    if (id >= m_segments.size()) return run;
    auto through = [&](EndRef e) -> std::optional<EndRef> {
        const NodeId nid = m_segments[e.segment].nodes[static_cast<usize>(e.end)];
        if (nid == kInvalidId || m_nodes[nid].kind != NodeKind::Joint) return std::nullopt;
        const TrackNode& n = m_nodes[nid];
        return n.ends[0] == e ? n.ends[1] : n.ends[0];
    };
    std::vector<SegmentId> back;
    EndRef e{id, End::Start};
    while (const auto o = through(e)) {
        if (o->segment == id || std::find(back.begin(), back.end(), o->segment) != back.end()) break;
        back.push_back(o->segment);
        e = {o->segment, o->end == End::Start ? End::Finish : End::Start};
    }
    run.assign(back.rbegin(), back.rend());
    run.push_back(id);
    e = {id, End::Finish};
    while (const auto o = through(e)) {
        if (std::find(run.begin(), run.end(), o->segment) != run.end()) break;
        run.push_back(o->segment);
        e = {o->segment, o->end == End::Start ? End::Finish : End::Start};
    }
    return run;
}

TrackNetwork::SplitResult TrackNetwork::splitSegment(SegmentId id, double s) {
    TE_ASSERT(id < m_segments.size());
    ++m_revision;
    const auto halves = m_segments[id].curve.split(s);
    const double cantStart = m_segments[id].cantStart, cantEnd = m_segments[id].cantEnd;
    const double length = m_segments[id].curve.length();
    const double cantMid = length > 0.0 ? cantStart + (cantEnd - cantStart) * (s / length) : cantStart;
    const NodeId finishNode = m_segments[id].nodes[static_cast<usize>(End::Finish)];
    const bool finishStop = m_segments[id].bufferStop[static_cast<usize>(End::Finish)];
    m_segments[id].bufferStop[static_cast<usize>(End::Finish)] = false;
    m_segments[id].curve = halves[0];
    m_segments[id].cantEnd = cantMid;
    m_segments[id].nodes[static_cast<usize>(End::Finish)] = kInvalidId;
    const SegmentId second = addSegment(halves[1], m_segments[id].gauge);
    m_segments[second].cantStart = cantMid;
    m_segments[second].cantEnd = cantEnd;
    m_segments[second].number = m_segments[id].number;
    m_segments[second].bufferStop[static_cast<usize>(End::Finish)] = finishStop;
    if (finishNode != kInvalidId) {
        retarget(finishNode, {id, End::Finish}, {second, End::Finish});
        m_segments[second].nodes[static_cast<usize>(End::Finish)] = finishNode;
    }
    const NodeId joint = connect({id, End::Finish}, {second, End::Start});
    return {id, second, joint};
}

NodeId TrackNetwork::insertSwitch(SegmentId id, double s, bool reverse, const CubicCurve& branch) {
    const SplitResult split = splitSegment(id, s);
    const SegmentId b = addSegment(branch, m_segments[id].gauge);
    // Turn the joint into a switch.
    TrackNode& sw = m_nodes[split.joint];
    sw.kind = NodeKind::Switch;
    sw.state = SwitchState::Straight;
    if (!reverse) {
        sw.ends = {EndRef{split.first, End::Finish}, EndRef{split.second, End::Start}, EndRef{b, End::Start}};
    } else {
        sw.ends = {EndRef{split.second, End::Start}, EndRef{split.first, End::Finish}, EndRef{b, End::Start}};
    }
    m_segments[b].nodes[static_cast<usize>(End::Start)] = split.joint;
    return split.joint;
}

std::optional<ClosestPoint> closestPoint(const CubicCurve& curve, const glm::dvec3& point, double maxDistance) {
    auto dist = [&](double s) {
        const glm::dvec3 p = curve.position(s);
        return std::hypot(p.x - point.x, p.z - point.z);
    };
    const double len = curve.length();
    // Cheap reject: every point of the curve is within `len` of each control point.
    double hull = std::numeric_limits<double>::max();
    for (const glm::dvec3& c : curve.controlPoints()) {
        hull = std::min(hull, std::hypot(c.x - point.x, c.z - point.z));
    }
    if (hull > maxDistance + len) return std::nullopt;
    const int samples = std::max(2, static_cast<int>(std::ceil(len)));
    double bestS = 0.0, bestD = std::numeric_limits<double>::max();
    for (int i = 0; i <= samples; ++i) {
        const double s = len * i / samples;
        const double d = dist(s);
        if (d < bestD) {
            bestD = d;
            bestS = s;
        }
    }
    // Refine with a golden-section search around the best sample.
    double lo = std::max(0.0, bestS - len / samples), hi = std::min(len, bestS + len / samples);
    for (int it = 0; it < 30; ++it) {
        const double m1 = lo + (hi - lo) * 0.382, m2 = lo + (hi - lo) * 0.618;
        if (dist(m1) < dist(m2)) hi = m2; else lo = m1;
    }
    const double s = (lo + hi) * 0.5;
    const double d = dist(s);
    if (d > maxDistance) return std::nullopt;
    return ClosestPoint{s, d};
}

std::optional<NearestResult> TrackNetwork::nearest(const glm::dvec3& point, double maxDistance) const {
    std::optional<NearestResult> best;
    for (SegmentId id = 0; id < m_segments.size(); ++id) {
        if (const auto c = closestPoint(m_segments[id].curve, point, maxDistance)) {
            if (!best || c->distance < best->distance) best = NearestResult{id, c->s, c->distance};
        }
    }
    return best;
}

TrackAnchor makeAnchor(const TrackNetwork& track, const TrackPosition& pos) {
    TrackAnchor a;
    if (pos.segment >= track.segments().size()) return a;
    a.curve = track.segment(pos.segment).curve.controlPoints();
    a.s = pos.s;
    a.direction = pos.direction;
    a.point = track.worldPosition(pos);
    a.facing = track.facing(pos);
    a.valid = true;
    return a;
}

std::optional<TrackPosition> resolveAnchor(const TrackNetwork& track, const TrackAnchor& a, double maxDistance) {
    if (!a.valid) return std::nullopt;
    const auto& segs = track.segments();
    // 1) The segment still exists unchanged: keep s and direction exactly.
    for (SegmentId id = 0; id < segs.size(); ++id) {
        if (segs[id].curve.controlPoints() == a.curve) return TrackPosition{id, a.s, a.direction};
    }
    // 2) Closest segment, preferring pieces of the old segment (they share its start or end).
    //    Near switch points the diverging and straight tracks are millimetres apart, so plain
    //    distance would pick an arbitrary one.
    auto shares = [&](const CubicCurve& c) {
        const auto& p = c.controlPoints();
        return glm::length(p[0] - a.curve[0]) < 1e-6 || glm::length(p[3] - a.curve[3]) < 1e-6;
    };
    std::optional<TrackPosition> best;
    double bestScore = std::numeric_limits<double>::max();
    for (SegmentId id = 0; id < segs.size(); ++id) {
        const auto c = closestPoint(segs[id].curve, a.point, maxDistance);
        if (!c) continue;
        const double score = c->distance + (shares(segs[id].curve) ? 0.0 : 1.0);
        if (score < bestScore) {
            bestScore = score;
            const glm::dvec3 t = segs[id].curve.tangent(c->s);
            best = TrackPosition{id, c->s, static_cast<i8>(glm::dot(t, a.facing) >= 0.0 ? 1 : -1)};
        }
    }
    return best;
}

std::optional<TrackNetwork::NodeAhead> TrackNetwork::nodeAhead(const TrackPosition& pos, double maxDistance,
                                                                bool switchesOnly) const {
    if (pos.segment >= m_segments.size()) return std::nullopt;
    SegmentId seg = pos.segment;
    End exit = pos.direction > 0 ? End::Finish : End::Start;
    double dist = pos.direction > 0 ? m_segments[seg].curve.length() - pos.s : pos.s;
    for (int hop = 0; hop < kMaxHops && dist <= maxDistance; ++hop) {
        const NodeId nid = m_segments[seg].nodes[static_cast<usize>(exit)];
        if (nid == kInvalidId) return std::nullopt;
        if (!switchesOnly || m_nodes[nid].kind == NodeKind::Switch) return NodeAhead{nid, dist};
        const EndRef entered = next({seg, exit});
        if (entered.segment == kInvalidId) return std::nullopt;
        seg = entered.segment;
        exit = entered.end == End::Start ? End::Finish : End::Start;
        dist += m_segments[seg].curve.length();
    }
    return std::nullopt;
}

std::vector<EndRef> TrackNetwork::freeEnds() const {
    std::vector<EndRef> out;
    for (SegmentId id = 0; id < m_segments.size(); ++id) {
        for (End e : {End::Start, End::Finish}) {
            if (m_segments[id].nodes[static_cast<usize>(e)] == kInvalidId) out.push_back({id, e});
        }
    }
    return out;
}

EndRef TrackNetwork::next(EndRef from) const {
    const NodeId nid = m_segments[from.segment].nodes[static_cast<usize>(from.end)];
    if (nid == kInvalidId) {
        return {};
    }
    const TrackNode& n = m_nodes[nid];
    if (n.kind == NodeKind::Joint) {
        return n.ends[0] == from ? n.ends[1] : n.ends[0];
    }
    if (n.ends[0] == from) { // facing move: follow the points
        return n.ends[n.state == SwitchState::Straight ? 1 : 2];
    }
    return n.ends[0]; // trailing move (trailing through a wrongly set switch is not modelled yet)
}

bool TrackNetwork::isRunThrough(EndRef from) const {
    const NodeId nid = m_segments[from.segment].nodes[static_cast<usize>(from.end)];
    if (nid == kInvalidId || m_nodes[nid].kind != NodeKind::Switch) return false;
    const TrackNode& n = m_nodes[nid];
    if (n.ends[0] == from) return false; // facing move
    return !(n.ends[n.state == SwitchState::Straight ? 1 : 2] == from);
}

AdvanceResult TrackNetwork::advance(const TrackPosition& pos, double distance,
                                    std::vector<NodeCrossing>* crossings) const {
    AdvanceResult r;
    r.position = pos;
    if (pos.segment >= m_segments.size()) {
        r.unused = distance;
        r.blocked = true;
        return r;
    }
    TrackPosition& p = r.position;
    double remaining = distance;
    for (int hop = 0; hop < kMaxHops; ++hop) {
        const double len = m_segments[p.segment].curve.length();
        const double target = p.s + remaining * p.direction; // in segment coordinates
        if (target >= 0.0 && target <= len) {
            p.s = target;
            return r;
        }
        const End exitEnd = target > len ? End::Finish : End::Start;
        const double overshoot = exitEnd == End::Finish ? target - len : -target; // > 0
        const double sign = remaining >= 0.0 ? 1.0 : -1.0;
        const EndRef entered = next({p.segment, exitEnd});
        if (entered.segment == kInvalidId) {
            p.s = exitEnd == End::Finish ? len : 0.0;
            r.unused = overshoot * sign;
            r.blocked = true;
            return r;
        }
        if (crossings) {
            crossings->push_back({m_segments[p.segment].nodes[static_cast<usize>(exitEnd)], {p.segment, exitEnd},
                                  entered});
        }
        // Motion inside the new segment: +1 if entering at its start.
        const double motion = entered.end == End::Start ? 1.0 : -1.0;
        p.segment = entered.segment;
        p.s = entered.end == End::Start ? 0.0 : m_segments[entered.segment].curve.length();
        p.direction = static_cast<i8>(motion * sign);
        remaining = overshoot * sign;
    }
    TE_ASSERT_MSG(false, "advance: too many hops (zero-length loop?)");
    return r;
}

glm::dvec3 TrackNetwork::worldPosition(const TrackPosition& pos) const {
    return m_segments[pos.segment].curve.position(pos.s);
}

glm::dvec3 TrackNetwork::facing(const TrackPosition& pos) const {
    return m_segments[pos.segment].curve.tangent(pos.s) * static_cast<double>(pos.direction);
}

glm::dvec3 TrackNetwork::endPosition(EndRef e) const {
    const TrackSegment& seg = m_segments[e.segment];
    return seg.curve.position(e.end == End::Finish ? seg.curve.length() : 0.0);
}

double TrackNetwork::totalLength() const noexcept {
    double sum = 0.0;
    for (const TrackSegment& s : m_segments) sum += s.curve.length();
    return sum;
}

std::vector<std::string> TrackNetwork::validate() const {
    std::vector<std::string> errors;
    constexpr double kMaxGap = 0.01;
    const double kMaxKinkCos = std::cos(glm::radians(0.5));
    for (NodeId nid = 0; nid < m_nodes.size(); ++nid) {
        const TrackNode& n = m_nodes[nid];
        const int count = n.kind == NodeKind::Joint ? 2 : 3;
        const glm::dvec3 p0 = endPosition(n.ends[0]);
        const glm::dvec3 d0 = outwardDirection(m_segments[n.ends[0].segment], n.ends[0].end);
        for (int i = 1; i < count; ++i) {
            const EndRef e = n.ends[static_cast<usize>(i)];
            const double gap = glm::length(endPosition(e) - p0);
            if (gap > kMaxGap) {
                errors.push_back(std::format("node {}: gap {:.3f} m to segment {}", nid, gap, e.segment));
            }
            // Ends meeting at a node must point in opposite directions (smooth pass-through).
            const double c = -glm::dot(d0, outwardDirection(m_segments[e.segment], e.end));
            if (c < kMaxKinkCos) {
                errors.push_back(std::format("node {}: kink {:.2f} deg to segment {}", nid,
                                             glm::degrees(std::acos(std::clamp(c, -1.0, 1.0))), e.segment));
            }
        }
    }
    for (SegmentId sid = 0; sid < m_segments.size(); ++sid) {
        if (m_segments[sid].curve.length() < 0.01) {
            errors.push_back(std::format("segment {}: zero length", sid));
        }
    }
    return errors;
}

} // namespace te::rail
