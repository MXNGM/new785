#include "te/dyn/chain.hpp"

#include "te/core/assert.hpp"

#include <algorithm>
#include <cmath>

namespace te::dyn {

double couplerSpringForce(const CouplerDef& c, double gap, bool coupled) noexcept {
    if (gap > c.slack) return coupled ? c.tensionStiffness * (gap - c.slack) : 0.0;
    if (gap >= 0.0) return 0.0;
    if (gap >= -c.bufferStroke) return c.bufferStiffness * gap;
    return -c.bufferStiffness * c.bufferStroke + c.solidStiffness * (gap + c.bufferStroke);
}

namespace {
double springSlope(const CouplerDef& c, double gap, bool coupled) noexcept {
    if (gap > c.slack) return coupled ? c.tensionStiffness : 0.0;
    if (gap >= 0.0) return 0.0;
    if (gap >= -c.bufferStroke) return c.bufferStiffness;
    return c.solidStiffness;
}
double harmonic(double a, double b) noexcept { return a > 0.0 && b > 0.0 ? 2.0 * a * b / (a + b) : 0.0; }
} // namespace

CouplerDef combineCouplers(const CouplerDef& a, const CouplerDef& b) noexcept {
    CouplerDef c;
    c.slack = a.slack + b.slack;            // both ends' play adds up
    c.bufferStroke = a.bufferStroke + b.bufferStroke;
    // Both ends' springs work in series: k = ka kb / (ka + kb) = harmonic mean / 2.
    c.tensionStiffness = 0.5 * harmonic(a.tensionStiffness, b.tensionStiffness);
    c.bufferStiffness = 0.5 * harmonic(a.bufferStiffness, b.bufferStiffness);
    c.solidStiffness = 0.5 * harmonic(a.solidStiffness, b.solidStiffness);
    c.damping = 0.5 * (a.damping + b.damping);
    return c;
}

void solveChain(std::span<ChainBody> bodies, std::span<ChainLink> links, double dt, std::vector<double>& scratch) {
    const std::size_t n = bodies.size();
    if (n == 0) return;
    TE_ASSERT(links.size() + 1 == n);

    // Linearize each link around its predicted gap: T(g') ~ a + b * (v'_front - v'_rear).
    // Layout of scratch: a[n-1], b[n-1], diag[n], rhs[n], c'[n].
    scratch.assign(3 * n + 2 * (n - 1), 0.0);
    double* a = scratch.data();
    double* b = a + (n - 1);
    double* diag = b + (n - 1);
    double* rhs = diag + n;
    double* cp = rhs + n;
    for (std::size_t j = 0; j + 1 < n; ++j) {
        const ChainLink& l = links[j];
        const double rel = bodies[j].v - bodies[j + 1].v;
        const double gp = l.gap + dt * rel;
        const double k = springSlope(l.def, gp, l.coupled);
        const bool engaged = (gp > l.def.slack && l.coupled) || gp < 0.0;
        a[j] = couplerSpringForce(l.def, gp, l.coupled) + k * (l.gap - gp);
        b[j] = k * dt + (engaged ? l.def.damping : 0.0);
    }
    // Tridiagonal system: (m_i + dt b_{i-1} + dt b_i) v'_i - dt b_{i-1} v'_{i-1} - dt b_i v'_{i+1}
    //                     = m_i v_i + dt (F_i - a_i + a_{i-1})
    for (std::size_t i = 0; i < n; ++i) {
        const double bPrev = i > 0 ? b[i - 1] : 0.0;
        const double bNext = i + 1 < n ? b[i] : 0.0;
        const double aPrev = i > 0 ? a[i - 1] : 0.0;
        const double aNext = i + 1 < n ? a[i] : 0.0;
        diag[i] = bodies[i].mass + dt * (bPrev + bNext);
        rhs[i] = bodies[i].mass * bodies[i].v + dt * (bodies[i].force - aNext + aPrev);
    }
    // Thomas algorithm; off-diagonals are -dt*b[j] on both sides.
    for (std::size_t i = 0; i < n; ++i) {
        const double lower = i > 0 ? -dt * b[i - 1] : 0.0;
        const double denom = diag[i] - (i > 0 ? lower * cp[i - 1] : 0.0);
        const double upper = i + 1 < n ? -dt * b[i] : 0.0;
        cp[i] = upper / denom;
        rhs[i] = (rhs[i] - (i > 0 ? lower * rhs[i - 1] : 0.0)) / denom;
    }
    for (std::size_t i = n; i-- > 0;) {
        double v = rhs[i];
        if (i + 1 < n) v -= cp[i] * bodies[i + 1].v;
        bodies[i].v = v; // back-substitution writes in place (bodies[i+1].v is already the new value)
    }
    // Report link forces with the new velocities.
    for (std::size_t j = 0; j + 1 < n; ++j) {
        links[j].force = a[j] + b[j] * (bodies[j].v - bodies[j + 1].v);
    }
    // Dissipative forces act last and can only bring a body to rest, never push it backwards
    // (this is what keeps a braked train standing on a grade).
    for (ChainBody& body : bodies) {
        const double dv = body.resist * dt / body.mass;
        body.v = std::abs(body.v) <= dv ? 0.0 : body.v - std::copysign(dv, body.v);
    }
}

} // namespace te::dyn
