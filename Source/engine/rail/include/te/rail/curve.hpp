#pragma once

// Track centerline (top of rail) as a cubic Bezier, parameterized by arc length.
// Callers only use s in meters [0, length]; the Bezier/LUT representation is an
// implementation detail so it can later be replaced by clothoids without API changes.

#include "te/core/types.hpp"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace te::rail {

class CubicCurve {
public:
    CubicCurve() = default;
    CubicCurve(const glm::dvec3& p0, const glm::dvec3& p1, const glm::dvec3& p2, const glm::dvec3& p3);

    [[nodiscard]] static CubicCurve straight(const glm::dvec3& a, const glm::dvec3& b);
    // Circular arc in a horizontal plane (y = center.y), point(a) = center + r * (cos a, 0, sin a).
    // Must span at most 90 degrees (split longer arcs).
    [[nodiscard]] static CubicCurve arcXZ(const glm::dvec3& center, double radius, double angle0, double angle1);
    // Smooth curve between two points with given directions (S-curves, transitions).
    [[nodiscard]] static CubicCurve hermite(const glm::dvec3& p0, const glm::dvec3& dir0, const glm::dvec3& p1,
                                            const glm::dvec3& dir1);

    [[nodiscard]] double length() const noexcept { return m_length; }
    [[nodiscard]] bool isStraight() const noexcept { return m_straight; }
    [[nodiscard]] glm::dvec3 position(double s) const noexcept;
    // Unit tangent in the direction of increasing s.
    [[nodiscard]] glm::dvec3 tangent(double s) const noexcept;
    [[nodiscard]] const std::array<glm::dvec3, 4>& controlPoints() const noexcept { return m_p; }
    // Splits at arc length s into [0, s] and [s, length].
    [[nodiscard]] std::array<CubicCurve, 2> split(double s) const;

private:
    [[nodiscard]] double paramAt(double s) const noexcept;
    [[nodiscard]] glm::dvec3 evaluate(double t) const noexcept;
    [[nodiscard]] glm::dvec3 derivative(double t) const noexcept;

    std::array<glm::dvec3, 4> m_p{};
    std::vector<double> m_lut; // cumulative arc length at t = i / (size - 1)
    double m_length = 0.0;
    bool m_straight = false;
};

} // namespace te::rail
