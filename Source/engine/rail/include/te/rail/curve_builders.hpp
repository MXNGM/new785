#pragma once

// Geometry helpers shared by the editor (preview) and the simulation (applying edit
// commands), so both produce bit-identical track from the same inputs.

#include "te/rail/curve.hpp"

#include <span>
#include <vector>

namespace te::rail {

inline constexpr double kMinRadius = 25.0;  // hard limit for laying track
inline constexpr double kWarnRadius = 40.0; // tight for 785 mm stock
inline constexpr double kGauge1435 = 1.435;

// Geometry of a turnout's diverging route: a circular arc of `radius` turning by `angle`.
struct TurnoutType {
    const char* name;
    double radius;
    double angle; // radians
    [[nodiscard]] double branchLength() const noexcept { return radius * angle; }
};
// Standard turnout per gauge: Rz 190-1:9 for 1435 mm, R 60 (20 m branch) for narrow gauge.
[[nodiscard]] TurnoutType standardTurnout(double gauge) noexcept;
// Turnouts the editor offers for a gauge (the first one is the standard).
[[nodiscard]] std::span<const TurnoutType> turnoutCatalog(double gauge) noexcept;
// Curve running `offset` metres to the left (+) or right (-) of `curve`, looking towards increasing s.
// Exact for straights, a close approximation for arcs.
[[nodiscard]] CubicCurve offsetCurve(const CubicCurve& curve, double offset);
// The curve rotated by `angle` [rad, about +Y] around `from`, then moved by (to - from).
[[nodiscard]] CubicCurve transformedCurve(const CubicCurve& curve, const glm::dvec3& from, const glm::dvec3& to,
                                          double angle);
inline constexpr double kTrackSpacingStation = 4.75; // typical track centre distance in stations [m]
inline constexpr double kTrackSpacingLine = 4.5;     // on open lines [m]

struct CurvePlan {
    std::vector<CubicCurve> pieces;
    double radius = 0.0; // 0 = straight
    bool valid = false;
    const char* problem = nullptr; // reason when !valid
};

// Horizontal track from p0 to target (y of p0 is kept). If startDir is non-zero, the track
// leaves p0 tangent to it (circular arc through target, split into <= 90 deg pieces);
// otherwise it is a straight line.
[[nodiscard]] CurvePlan planTrack(const glm::dvec3& p0, const glm::dvec3& startDir, const glm::dvec3& target);

// Smooth connection between two ends: leaves p0 along dir0, arrives at p1 travelling along dir1.
[[nodiscard]] CurvePlan planConnection(const glm::dvec3& p0, const glm::dvec3& dir0, const glm::dvec3& p1,
                                       const glm::dvec3& dir1);

// Diverging track of a turnout starting at p0 (the points), to the left or right of travel
// direction dir. "left" = towards (dir.z, 0, -dir.x).
[[nodiscard]] CubicCurve turnoutBranch(const glm::dvec3& p0, const glm::dvec3& dir, bool left,
                                       const TurnoutType& type);

// Point reached by a track of the given length leaving p0 along dir, turning with `radius`
// (0 = straight) to the left or right. Feeding it to planTrack reproduces exactly that track.
[[nodiscard]] glm::dvec3 endOfTrack(const glm::dvec3& p0, const glm::dvec3& dir, double length, double radius,
                                    bool left);

} // namespace te::rail
