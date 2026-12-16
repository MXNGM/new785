#include "te/rail/curve_builders.hpp"

#include <cmath>
#include <numbers>

namespace te::rail {
namespace {
constexpr double kPi = std::numbers::pi;

glm::dvec3 flat(const glm::dvec3& v) { return {v.x, 0.0, v.z}; }

// Arc starting at p0 with unit horizontal direction d, around center c, sweeping `sweep` radians
// (sign = direction of the angle in arcXZ's convention).
std::vector<CubicCurve> arcPieces(const glm::dvec3& c, double r, double a0, double sweep) {
    std::vector<CubicCurve> out;
    const int n = std::max(1, static_cast<int>(std::ceil(std::abs(sweep) / (kPi / 2) - 1e-9)));
    for (int i = 0; i < n; ++i) {
        out.push_back(CubicCurve::arcXZ(c, r, a0 + sweep * i / n, a0 + sweep * (i + 1) / n));
    }
    return out;
}

// Signed sweep from a0 to a1 going in the given rotational sense (+1 = increasing angle).
double sweepBetween(double a0, double a1, double sense) {
    double d = a1 - a0;
    if (sense > 0) {
        while (d <= 0) d += 2 * kPi;
        while (d > 2 * kPi) d -= 2 * kPi;
    } else {
        while (d >= 0) d -= 2 * kPi;
        while (d < -2 * kPi) d += 2 * kPi;
    }
    return d;
}

} // namespace

CurvePlan planTrack(const glm::dvec3& p0, const glm::dvec3& startDir, const glm::dvec3& target) {
    CurvePlan plan;
    const glm::dvec3 p1(target.x, p0.y, target.z);
    const glm::dvec3 v = p1 - p0;
    const double dist = glm::length(v);
    if (dist < 1.0) {
        plan.problem = "too short";
        return plan;
    }
    const glm::dvec3 df = flat(startDir);
    if (glm::length(df) < 1e-9) {
        plan.pieces.push_back(CubicCurve::straight(p0, p1));
        plan.valid = true;
        return plan;
    }
    const glm::dvec3 d = glm::normalize(df);
    const glm::dvec3 left(d.z, 0.0, -d.x); // perpendicular in the horizontal plane
    const double along = glm::dot(v, d);
    const double side = glm::dot(v, left);
    if (std::abs(side) < 1e-6 * dist) {
        if (along <= 0.0) {
            plan.problem = "target behind the end";
            return plan;
        }
        plan.pieces.push_back(CubicCurve::straight(p0, p1));
        plan.valid = true;
        return plan;
    }
    // Circle tangent to d at p0 through p1: R = |v|^2 / (2 * side), center on the `left` side if side > 0.
    const double rSigned = dist * dist / (2.0 * side);
    const glm::dvec3 c = p0 + left * rSigned;
    const double r = std::abs(rSigned);
    const double a0 = std::atan2(p0.z - c.z, p0.x - c.x);
    const double a1 = std::atan2(p1.z - c.z, p1.x - c.x);
    // arcXZ tangent at angle a is (-sin a, 0, cos a); pick the sense that matches d.
    const double sense = glm::dot(glm::dvec3(-std::sin(a0), 0.0, std::cos(a0)), d) >= 0.0 ? 1.0 : -1.0;
    const double sweep = sweepBetween(a0, a1, sense);
    plan.radius = r;
    if (std::abs(sweep) > kPi + 1e-9) {
        plan.problem = "arc over 180 deg";
        return plan;
    }
    plan.pieces = arcPieces(glm::dvec3(c.x, p0.y, c.z), r, a0, sweep);
    if (r < kMinRadius) {
        plan.problem = "radius below 25 m";
        return plan;
    }
    plan.valid = true;
    return plan;
}

CurvePlan planConnection(const glm::dvec3& p0, const glm::dvec3& dir0, const glm::dvec3& p1, const glm::dvec3& dir1) {
    CurvePlan plan;
    const double dist = glm::length(p1 - p0);
    if (dist < 1.0) {
        plan.problem = "too short";
        return plan;
    }
    if (glm::dot(dir0, p1 - p0) <= 0.0 || glm::dot(dir1, p1 - p0) <= 0.0) {
        plan.problem = "ends face away from each other";
        return plan;
    }
    plan.pieces.push_back(CubicCurve::hermite(p0, dir0, p1, dir1));
    plan.valid = true;
    return plan;
}

TurnoutType standardTurnout(double gauge) noexcept {
    if (gauge > 1.2) return {"Rz 190-1:9", 190.0, std::atan(1.0 / 9.0)};
    return {"R 60 (785 mm)", 60.0, 20.0 / 60.0};
}

CubicCurve transformedCurve(const CubicCurve& curve, const glm::dvec3& from, const glm::dvec3& to, double angle) {
    const double c = std::cos(angle), sn = std::sin(angle);
    auto map = [&](const glm::dvec3& p) {
        const glm::dvec3 d = p - from;
        return glm::dvec3(from.x + d.x * c + d.z * sn, p.y + (to.y - from.y), from.z - d.x * sn + d.z * c) +
               glm::dvec3(to.x - from.x, 0.0, to.z - from.z);
    };
    const auto& p = curve.controlPoints();
    return CubicCurve(map(p[0]), map(p[1]), map(p[2]), map(p[3]));
}

std::span<const TurnoutType> turnoutCatalog(double gauge) noexcept {
    static const TurnoutType standard[] = {{"Rz 190-1:9", 190.0, std::atan(1.0 / 9.0)},
                                           {"Rz 300-1:9", 300.0, std::atan(1.0 / 9.0)},
                                           {"Rz 500-1:12", 500.0, std::atan(1.0 / 12.0)}};
    static const TurnoutType narrow[] = {{"R 60 (narrow)", 60.0, 20.0 / 60.0}};
    if (gauge > 1.2) return standard;
    return narrow;
}

CubicCurve offsetCurve(const CubicCurve& curve, double offset) {
    auto side = [&](double s) {
        const glm::dvec3 d = glm::normalize(flat(curve.tangent(s)));
        return glm::dvec3(d.z, 0.0, -d.x) * offset;
    };
    const double len = curve.length();
    const glm::dvec3 a = curve.position(0.0) + side(0.0);
    const glm::dvec3 b = curve.position(len) + side(len);
    if (curve.isStraight()) return CubicCurve::straight(a, b);
    // Same handles scaled by the length ratio: exact for circular arcs, close for gentle curves.
    const auto& c = curve.controlPoints();
    const double chord = glm::length(c[3] - c[0]);
    const double k = chord > 1e-9 ? glm::length(b - a) / chord : 1.0;
    return CubicCurve(a, a + (c[1] - c[0]) * k, b + (c[2] - c[3]) * k, b);
}

CubicCurve turnoutBranch(const glm::dvec3& p0, const glm::dvec3& dir, bool left, const TurnoutType& type) {
    const glm::dvec3 d = glm::normalize(flat(dir));
    const glm::dvec3 l(d.z, 0.0, -d.x);
    const glm::dvec3 c = p0 + l * (left ? type.radius : -type.radius);
    const double a0 = std::atan2(p0.z - c.z, p0.x - c.x);
    const double sense = glm::dot(glm::dvec3(-std::sin(a0), 0.0, std::cos(a0)), d) >= 0.0 ? 1.0 : -1.0;
    return CubicCurve::arcXZ(glm::dvec3(c.x, p0.y, c.z), type.radius, a0, a0 + sense * type.angle);
}

glm::dvec3 endOfTrack(const glm::dvec3& p0, const glm::dvec3& dir, double length, double radius, bool left) {
    const glm::dvec3 d = glm::normalize(flat(dir));
    if (radius <= 0.0) return p0 + d * length;
    const glm::dvec3 l(d.z, 0.0, -d.x);
    const glm::dvec3 c = p0 + l * (left ? radius : -radius);
    const double a0 = std::atan2(p0.z - c.z, p0.x - c.x);
    const double sense = glm::dot(glm::dvec3(-std::sin(a0), 0.0, std::cos(a0)), d) >= 0.0 ? 1.0 : -1.0;
    const double a1 = a0 + sense * length / radius;
    return {c.x + radius * std::cos(a1), p0.y, c.z + radius * std::sin(a1)};
}

} // namespace te::rail
