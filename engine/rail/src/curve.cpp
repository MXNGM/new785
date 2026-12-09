#include "te/rail/curve.hpp"

#include <algorithm>
#include <cmath>

namespace te::rail {
namespace {
constexpr double kLutStep = 0.25; // meters of control polygon per LUT sample

double distanceToLine(const glm::dvec3& p, const glm::dvec3& a, const glm::dvec3& b) {
    const glm::dvec3 ab = b - a;
    const double len2 = glm::dot(ab, ab);
    if (len2 <= 0.0) return glm::length(p - a);
    const double t = glm::dot(p - a, ab) / len2;
    return glm::length(p - (a + ab * t));
}
} // namespace

CubicCurve::CubicCurve(const glm::dvec3& p0, const glm::dvec3& p1, const glm::dvec3& p2, const glm::dvec3& p3)
    : m_p{p0, p1, p2, p3} {
    m_straight = distanceToLine(p1, p0, p3) < 1e-6 && distanceToLine(p2, p0, p3) < 1e-6 &&
                 glm::dot(p1 - p0, p3 - p0) >= 0.0 && glm::dot(p3 - p2, p3 - p0) >= 0.0;
    const double polygon = glm::length(p1 - p0) + glm::length(p2 - p1) + glm::length(p3 - p2);
    const auto samples = static_cast<usize>(std::clamp(std::ceil(polygon / kLutStep), 16.0, 65536.0));
    m_lut.resize(samples + 1);
    m_lut[0] = 0.0;
    glm::dvec3 prev = p0;
    for (usize i = 1; i <= samples; ++i) {
        const glm::dvec3 cur = evaluate(static_cast<double>(i) / static_cast<double>(samples));
        m_lut[i] = m_lut[i - 1] + glm::length(cur - prev);
        prev = cur;
    }
    m_length = m_lut.back();
}

CubicCurve CubicCurve::straight(const glm::dvec3& a, const glm::dvec3& b) {
    return {a, a + (b - a) / 3.0, a + (b - a) * (2.0 / 3.0), b};
}

CubicCurve CubicCurve::arcXZ(const glm::dvec3& c, double r, double a0, double a1) {
    const double theta = a1 - a0;
    const double k = 4.0 / 3.0 * std::tan(theta / 4.0) * r; // signed with theta
    const glm::dvec3 e0(std::cos(a0), 0.0, std::sin(a0));
    const glm::dvec3 e1(std::cos(a1), 0.0, std::sin(a1));
    const glm::dvec3 t0(-std::sin(a0), 0.0, std::cos(a0));
    const glm::dvec3 t1(-std::sin(a1), 0.0, std::cos(a1));
    const glm::dvec3 p0 = c + e0 * r;
    const glm::dvec3 p3 = c + e1 * r;
    return {p0, p0 + t0 * k, p3 - t1 * k, p3};
}

CubicCurve CubicCurve::hermite(const glm::dvec3& p0, const glm::dvec3& dir0, const glm::dvec3& p1,
                               const glm::dvec3& dir1) {
    const double handle = glm::length(p1 - p0) / 3.0;
    return {p0, p0 + glm::normalize(dir0) * handle, p1 - glm::normalize(dir1) * handle, p1};
}

glm::dvec3 CubicCurve::evaluate(double t) const noexcept {
    const double u = 1.0 - t;
    return m_p[0] * (u * u * u) + m_p[1] * (3.0 * u * u * t) + m_p[2] * (3.0 * u * t * t) + m_p[3] * (t * t * t);
}

glm::dvec3 CubicCurve::derivative(double t) const noexcept {
    const double u = 1.0 - t;
    return (m_p[1] - m_p[0]) * (3.0 * u * u) + (m_p[2] - m_p[1]) * (6.0 * u * t) + (m_p[3] - m_p[2]) * (3.0 * t * t);
}

double CubicCurve::paramAt(double s) const noexcept {
    if (m_lut.size() < 2 || s <= 0.0) return 0.0;
    if (s >= m_length) return 1.0;
    const auto it = std::upper_bound(m_lut.begin(), m_lut.end(), s);
    const auto i = static_cast<usize>(it - m_lut.begin()) - 1;
    const double segLen = m_lut[i + 1] - m_lut[i];
    const double f = segLen > 0.0 ? (s - m_lut[i]) / segLen : 0.0;
    return (static_cast<double>(i) + f) / static_cast<double>(m_lut.size() - 1);
}

std::array<CubicCurve, 2> CubicCurve::split(double s) const {
    const double t = paramAt(s);
    const glm::dvec3 p01 = glm::mix(m_p[0], m_p[1], t);
    const glm::dvec3 p12 = glm::mix(m_p[1], m_p[2], t);
    const glm::dvec3 p23 = glm::mix(m_p[2], m_p[3], t);
    const glm::dvec3 p012 = glm::mix(p01, p12, t);
    const glm::dvec3 p123 = glm::mix(p12, p23, t);
    const glm::dvec3 mid = glm::mix(p012, p123, t);
    return {CubicCurve(m_p[0], p01, p012, mid), CubicCurve(mid, p123, p23, m_p[3])};
}

glm::dvec3 CubicCurve::position(double s) const noexcept {
    return evaluate(paramAt(s));
}

glm::dvec3 CubicCurve::tangent(double s) const noexcept {
    glm::dvec3 d = derivative(paramAt(s));
    const double len = glm::length(d);
    if (len < 1e-12) {
        d = m_p[3] - m_p[0];
        return glm::normalize(d);
    }
    return d / len;
}

} // namespace te::rail
