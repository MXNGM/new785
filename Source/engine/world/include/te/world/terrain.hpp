#pragma once

// Height grid of a station: heights above the station origin level (y = 0), regular cells in (x, z).

#include "te/core/types.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace te::world {

struct Terrain {
    double x0 = 0.0, z0 = 0.0; // position of node (0, 0)
    double cell = 8.0;         // node spacing [m]
    int nx = 0, nz = 0;        // nodes
    std::vector<float> h;      // nx * nz, row after row along x

    [[nodiscard]] bool empty() const noexcept { return nx < 2 || nz < 2 || h.size() != static_cast<usize>(nx) * static_cast<usize>(nz); }

    [[nodiscard]] double node(int i, int k) const noexcept {
        return h[static_cast<usize>(std::clamp(k, 0, nz - 1)) * static_cast<usize>(nx) + static_cast<usize>(std::clamp(i, 0, nx - 1))];
    }

    // Like at(), but outside the grid the ground falls away (`fall` m per metre of distance): a far horizon that never rises above
    // a viewer standing lower than the grid edge.
    [[nodiscard]] double atFar(double x, double z, double fall) const noexcept {
        if (empty()) return 0.0;
        const double dx = std::max({x0 - x, x - (x0 + (nx - 1) * cell), 0.0}), dz = std::max({z0 - z, z - (z0 + (nz - 1) * cell), 0.0});
        return at(x, z) - fall * std::max(dx, dz);
    }

    // Height at (x, z), clamped to the grid edge; 0 without a grid. Cells are split along the (i, k)-(i + 1, k + 1) diagonal,
    // the same triangles the ground mesh uses.
    [[nodiscard]] double at(double x, double z) const noexcept {
        if (empty()) return 0.0;
        const double fx = std::clamp((x - x0) / cell, 0.0, static_cast<double>(nx - 1));
        const double fz = std::clamp((z - z0) / cell, 0.0, static_cast<double>(nz - 1));
        const int i = std::min(static_cast<int>(fx), nx - 2), k = std::min(static_cast<int>(fz), nz - 2);
        const double tx = fx - i, tz = fz - k;
        const double h00 = node(i, k), h10 = node(i + 1, k), h01 = node(i, k + 1), h11 = node(i + 1, k + 1);
        return tx >= tz ? h00 + tx * (h10 - h00) + tz * (h11 - h10) : h00 + tz * (h01 - h00) + tx * (h11 - h01);
    }
};

} // namespace te::world
