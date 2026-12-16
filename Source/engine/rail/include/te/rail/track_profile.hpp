#pragma once

// Vertical profile and cant of the track, derived from the segment geometry.

#include "te/rail/track_network.hpp"

#include <algorithm>
#include <cmath>

namespace te::rail {

inline constexpr double kMaxCant = 0.16;           // [m]
inline constexpr double kCantDeficiency = 0.13;    // permitted [m] (ASSUMPTION: PKP-like value for passenger stock)
inline constexpr double kCantRailDistance = 1.5;   // distance between the rail contact points [m]

[[nodiscard]] inline double cantAt(const TrackSegment& seg, double s) noexcept {
    const double len = seg.curve.length();
    return len > 0.0 ? seg.cantStart + (seg.cantEnd - seg.cantStart) * std::clamp(s / len, 0.0, 1.0) : seg.cantStart;
}

// Roll angle of the track plane at s [rad], + raises the right rail.
[[nodiscard]] inline double rollAt(const TrackSegment& seg, double s) noexcept {
    return std::asin(std::clamp(cantAt(seg, s) / seg.gauge, -0.5, 0.5));
}

// Slope at s in per mille along the direction of increasing s (+ = climbing).
[[nodiscard]] inline double gradePermille(const CubicCurve& curve, double s) noexcept {
    const glm::dvec3 t = curve.tangent(s);
    const double h = std::sqrt(t.x * t.x + t.z * t.z);
    return h > 1e-9 ? t.y / h * 1000.0 : 0.0;
}

// Curve radius at s, estimated over +-1 m; 0 = straight.
[[nodiscard]] inline double curveRadiusAt(const CubicCurve& c, double s) noexcept {
    if (c.isStraight()) return 0.0;
    const double s0 = std::max(0.0, s - 1.0), s1 = std::min(c.length(), s + 1.0);
    const glm::dvec3 t0 = c.tangent(s0), t1 = c.tangent(s1);
    const double angle = std::abs(std::atan2(t0.x * t1.z - t0.z * t1.x, t0.x * t1.x + t0.z * t1.z));
    return angle < 1e-6 ? 0.0 : (s1 - s0) / angle;
}

// Highest speed through a curve of `radius` with `cant` [m] and the permitted deficiency [m/s].
[[nodiscard]] inline double maxCurveSpeed(double radius, double cant, double deficiency = kCantDeficiency) noexcept {
    if (radius <= 0.0) return 1e9;
    return std::sqrt(9.81 * radius * std::max(cant + deficiency, 0.0) / kCantRailDistance);
}

// Cant that balances speed `v` [m/s] in a curve of `radius` [m], less the deficiency, clamped.
[[nodiscard]] inline double recommendedCant(double radius, double v, double deficiency = kCantDeficiency) noexcept {
    if (radius <= 0.0) return 0.0;
    return std::clamp(v * v * kCantRailDistance / (9.81 * radius) - deficiency, 0.0, kMaxCant);
}

} // namespace te::rail
