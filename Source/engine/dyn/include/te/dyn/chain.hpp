#pragma once

// 1D dynamics of a coupled chain of vehicles (a consist), integrated linearly-implicitly:
// stiff couplers and buffers stay stable at the 60 Hz tick without substeps, and one tick
// costs O(n) (tridiagonal solve). Pure math: knows nothing about tracks.

#include "te/dyn/vehicle_def.hpp"

#include <span>
#include <vector>

namespace te::dyn {

struct ChainBody {
    double mass = 1.0;
    double v = 0.0;       // along the chain axis (+ = towards body 0)
    double force = 0.0;   // conservative/driving forces (traction, gravity) [N]
    double resist = 0.0;  // magnitude of dissipative forces (brake, resistance); never reverses motion [N]
};

// Link between body i (front) and i + 1 (rear).
struct ChainLink {
    double gap = 0.0;  // 0 = buffers just touching; > slack = coupler pulling; < 0 = buffers compressed
    CouplerDef def;
    bool coupled = true; // false = only buffers (contact of two separate trains, or uncoupled)
    bool hoses = true;   // brake hoses joined (only possible when coupled)
    double force = 0.0; // out: tension (+) / compression (-) after the step [N]
};

// Coupler characteristic: tension (+) / compression (-) at a gap, without damping.
[[nodiscard]] double couplerSpringForce(const CouplerDef& c, double gap, bool coupled = true) noexcept;
// Combined coupler of two vehicle ends.
[[nodiscard]] CouplerDef combineCouplers(const CouplerDef& a, const CouplerDef& b) noexcept;

// Advances body velocities by dt. Gaps are NOT moved here (the caller moves bodies along the
// track and updates gaps from the distances actually travelled). scratch is reused memory.
void solveChain(std::span<ChainBody> bodies, std::span<ChainLink> links, double dt, std::vector<double>& scratch);

} // namespace te::dyn
