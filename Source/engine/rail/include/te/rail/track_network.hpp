#pragma once

// Track graph: segments (curves) joined at nodes. A node is a plain joint (2 ends)
// or a switch (common end + straight + diverging). advance() is the only code that
// walks the topology; everything else (vehicles, signalling) goes through it.

#include "te/rail/curve.hpp"

#include <array>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace te::rail {

using SegmentId = u32;
using NodeId = u32;
inline constexpr u32 kInvalidId = std::numeric_limits<u32>::max();
inline constexpr double kGauge785 = 0.785;

enum class End : u8 { Start = 0, Finish = 1 };

struct EndRef {
    SegmentId segment = kInvalidId;
    End end = End::Start;
    friend bool operator==(const EndRef&, const EndRef&) = default;
};

struct TrackSegment {
    CubicCurve curve;
    double gauge = kGauge785;
    double cantStart = 0.0; // cant at s = 0 [m]: + raises the right rail (looking towards +s)
    double cantEnd = 0.0;   // at the end; linear ramp in between
    std::array<NodeId, 2> nodes{kInvalidId, kInvalidId}; // [Start], [Finish]
    u16 number = 0;                                      // track number on the station diagram (0 = none)
    std::array<bool, 2> bufferStop{false, false};        // buffer stop at a free [Start] / [Finish] end
};

enum class NodeKind : u8 { Joint, Switch };
enum class SwitchState : u8 { Straight = 0, Diverging = 1 };

struct TrackNode {
    NodeKind kind = NodeKind::Joint;
    // Joint: ends[0..1]. Switch: ends[0] = common (points side), [1] = straight, [2] = diverging.
    std::array<EndRef, 3> ends{};
    SwitchState state = SwitchState::Straight;
    u16 number = 0; // switch number as on the station diagram (0 = none)
};

// Where a vehicle (or any point) is: s meters from the segment start, and which way
// it faces: +1 = towards increasing s, -1 = towards decreasing s.
struct TrackPosition {
    SegmentId segment = kInvalidId;
    double s = 0.0;
    i8 direction = 1;
};

struct NearestResult {
    SegmentId segment = kInvalidId;
    double s = 0.0;
    double distance = 0.0; // horizontal (XZ) distance
};

// A node passed during advance(): left segment end `from`, entered `to`.
struct NodeCrossing {
    NodeId node = kInvalidId;
    EndRef from;
    EndRef to;
};

struct AdvanceResult {
    TrackPosition position;
    double unused = 0.0;  // signed distance that could not be travelled (end of track)
    bool blocked = false; // hit an open track end
};

class TrackNetwork {
public:
    SegmentId addSegment(const CubicCurve& curve, double gauge = kGauge785);
    NodeId connect(EndRef a, EndRef b);
    NodeId addSwitch(EndRef common, EndRef straight, EndRef diverging);
    void setSwitch(NodeId node, SwitchState state);
    void setSwitchNumber(NodeId node, u16 number);
    // Replaces the geometry of a segment (same topology). Callers keep the end points joined.
    void setSegmentCurve(SegmentId id, const CubicCurve& curve);
    void setSegmentCant(SegmentId id, double start, double end);
    void setSegmentNumber(SegmentId id, u16 number);
    // Buffer stop at a free end (connecting the end later removes it).
    void setBufferStop(EndRef e, bool on);
    // Segments joined to `id` through plain joints (one station track between switches / ends), in order.
    [[nodiscard]] std::vector<SegmentId> trackRun(SegmentId id) const;
    // Smallest number above all used ones (for a newly placed switch).
    [[nodiscard]] u16 nextSwitchNumber() const noexcept;
    void clear();

    // --- Editing (ids may be renumbered by removeSegment; positions held elsewhere must be re-resolved) ---
    // Removes a segment. Joints at its ends disappear; a switch losing a branch becomes a joint,
    // a switch losing its common end disappears.
    void removeSegment(SegmentId id);
    // Splits a segment at s (0 < s < length) and joins the halves. Returns {first, second, joint}.
    struct SplitResult {
        SegmentId first, second;
        NodeId joint;
    };
    SplitResult splitSegment(SegmentId id, double s);
    // Splits `id` at s and inserts a switch whose diverging track is `branch` (must start at the
    // split point). reverse = points face decreasing s. Returns the new switch node.
    NodeId insertSwitch(SegmentId id, double s, bool reverse, const CubicCurve& branch);

    // Closest point on any segment, measured horizontally; nullopt if farther than maxDistance.
    // Linear scan over segments (a per-tile grid comes with big maps).
    [[nodiscard]] std::optional<NearestResult> nearest(const glm::dvec3& point, double maxDistance) const;
    [[nodiscard]] std::vector<EndRef> freeEnds() const;
    // First node ahead of pos (in its facing direction) within maxDistance; switchesOnly skips joints.
    struct NodeAhead {
        NodeId node = kInvalidId;
        double distance = 0.0;
    };
    // Distance along the track from `from` (in its facing direction, following switch states)
    // to the point `to`, if reached within maxDistance.
    [[nodiscard]] std::optional<double> distanceTo(const TrackPosition& from, const TrackPosition& to,
                                                   double maxDistance) const;
    [[nodiscard]] std::optional<NodeAhead> nodeAhead(const TrackPosition& pos, double maxDistance,
                                                     bool switchesOnly) const;
    // Incremented on every change (geometry, topology or switch state).
    [[nodiscard]] u64 revision() const noexcept { return m_revision; }

    // Moves `distance` meters forward (negative = backward) in the frame of pos.direction.
    // Optionally reports every node passed, in order (switch run-through detection, signals later).
    [[nodiscard]] AdvanceResult advance(const TrackPosition& pos, double distance,
                                        std::vector<NodeCrossing>* crossings = nullptr) const;
    // True if passing from `from` through its switch is a trailing move against the set route
    // (the wheels would force the points over: "rozprucie zwrotnicy").
    [[nodiscard]] bool isRunThrough(EndRef from) const;

    [[nodiscard]] glm::dvec3 worldPosition(const TrackPosition& pos) const;
    // Unit vector the position faces (segment tangent times direction).
    [[nodiscard]] glm::dvec3 facing(const TrackPosition& pos) const;
    [[nodiscard]] glm::dvec3 endPosition(EndRef e) const;

    // The end reached when leaving `from` into its node (respects switch state); invalid if open end.
    [[nodiscard]] EndRef next(EndRef from) const;

    // Geometric/topological consistency (gaps > 1 cm, kinks > 0.5 deg, bad switches).
    [[nodiscard]] std::vector<std::string> validate() const;

    [[nodiscard]] const std::vector<TrackSegment>& segments() const noexcept { return m_segments; }
    [[nodiscard]] const std::vector<TrackNode>& nodes() const noexcept { return m_nodes; }
    [[nodiscard]] const TrackSegment& segment(SegmentId id) const { return m_segments[id]; }
    [[nodiscard]] const TrackNode& node(NodeId id) const { return m_nodes[id]; }
    [[nodiscard]] double totalLength() const noexcept;

private:
    void attach(EndRef e, NodeId node);
    void retarget(NodeId node, EndRef from, EndRef to);

    std::vector<TrackSegment> m_segments;
    std::vector<TrackNode> m_nodes;
    u64 m_revision = 0;
};

struct ClosestPoint {
    double s = 0.0;
    double distance = 0.0; // horizontal
};
// Closest point of one curve to `point` (horizontal distance), nullopt if beyond maxDistance.
[[nodiscard]] std::optional<ClosestPoint> closestPoint(const CubicCurve& curve, const glm::dvec3& point,
                                                       double maxDistance);

// A track position stored by geometry instead of ids, so it survives edits that renumber,
// split or remove segments (vehicles, markers held across editor operations).
struct TrackAnchor {
    std::array<glm::dvec3, 4> curve{};
    double s = 0.0;
    i8 direction = 1;
    glm::dvec3 point{0.0};
    glm::dvec3 facing{0.0};
    bool valid = false;
};
[[nodiscard]] TrackAnchor makeAnchor(const TrackNetwork& track, const TrackPosition& pos);
[[nodiscard]] std::optional<TrackPosition> resolveAnchor(const TrackNetwork& track, const TrackAnchor& anchor,
                                                         double maxDistance = 5.0);

// Unit vector pointing out of the segment at end e (direction of travel when leaving it).
[[nodiscard]] glm::dvec3 outwardDirection(const TrackSegment& segment, End e);

} // namespace te::rail
