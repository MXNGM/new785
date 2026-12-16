#pragma once

// Station layout helpers: fouling points (ukresy), useful track lengths, crossovers and
// turnout ladders. Pure geometry/topology, shared by the editor preview and the simulation.

#include "te/rail/curve_builders.hpp"
#include "te/rail/track_network.hpp"

#include <optional>
#include <vector>

namespace te::rail {

// Centre distance of two diverging tracks at the fouling point (ukres): 3.5 m on 1435 mm (Id-1).
// Other gauges scaled by the loading gauge width ratio (ASSUMPTION).
[[nodiscard]] double foulingSpacing(double gauge) noexcept;

struct FoulingPoint {
    NodeId node = kInvalidId;
    double distance = 0.0; // from the points along each branch [m]
    glm::dvec3 straight{0.0};
    glm::dvec3 diverging{0.0};
};
// Fouling point of a switch: where its two branches are foulingSpacing apart (nullopt if never within 200 m).
[[nodiscard]] std::optional<FoulingPoint> foulingPoint(const TrackNetwork& track, NodeId node);

struct TrackLengths {
    double total = 0.0;
    double useful = 0.0; // between fouling points of the switches at its ends (and buffer stops / open ends)
};
// Lengths of the station track `run` (TrackNetwork::trackRun).
[[nodiscard]] TrackLengths trackLengths(const TrackNetwork& track, const std::vector<SegmentId>& run);

// Crossover from a track to a parallel one `offset` metres to the left (+) or right (-):
// turnout, straight 1:n, turnout. p0/dir: points of the first turnout and the travel direction.
struct CrossoverPlan {
    CubicCurve first;              // diverging track of the first turnout
    std::optional<CubicCurve> middle;
    CubicCurve second;             // diverging track of the second turnout (starts at its points)
    glm::dvec3 secondPoints{0.0};  // points of the second turnout, on the other track
    glm::dvec3 secondDir{0.0};     // facing direction of the second turnout
    bool valid = false;
    const char* problem = nullptr;
};
[[nodiscard]] CrossoverPlan planCrossover(const glm::dvec3& p0, const glm::dvec3& dir, double offset,
                                          const TurnoutType& type);

// Turnout ladder: `count` new parallel tracks (spacing, length) fed from a diagonal that leaves
// the track at p0 through a turnout. The last track is reached by a curve, the others by turnouts.
struct LadderPlan {
    CubicCurve first;              // diverging track of the turnout on the main track
    CubicCurve diagonal;           // from the end of `first` to the start of the last curve
    std::vector<double> switchAt;  // s on the diagonal of turnouts 1..count-1
    std::vector<CubicCurve> branches;
    CubicCurve lastCurve;
    std::vector<CubicCurve> tracks; // count parallel tracks (the last one after lastCurve)
    bool valid = false;
    const char* problem = nullptr;
};
[[nodiscard]] LadderPlan planLadder(const glm::dvec3& p0, const glm::dvec3& dir, bool left, int count, double spacing,
                                    double length, const TurnoutType& type);

} // namespace te::rail
