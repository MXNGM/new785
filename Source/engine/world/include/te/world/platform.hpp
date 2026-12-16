#pragma once

// Platform piece: centre line from (x0, z0) to (x1, z1) on the ground plane, width and the
// height of its top above the rail head. Plain boxes for now; stored in stations and in tiles.

#include "te/rail/track_network.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace te::world {

inline constexpr double kPlatformHeights[] = {0.55, 0.76, 0.96}; // above the rail head [m]
inline constexpr double kPlatformClearance = 1.75;               // edge to track axis, at least [m]
inline constexpr double kMinPlatformLength = 5.0;

struct PlatformPiece {
    double x0 = 0, z0 = 0, x1 = 0, z1 = 0, width = 0;
    double height = 0.76;
    [[nodiscard]] double length() const noexcept { return std::hypot(x1 - x0, z1 - z0); }
};

// Distance of (x, z) from the platform rectangle (0 inside).
[[nodiscard]] inline double platformDistance(const PlatformPiece& p, double x, double z) noexcept {
    const double len = p.length();
    if (len < 1e-9) return std::hypot(x - p.x0, z - p.z0);
    const double ux = (p.x1 - p.x0) / len, uz = (p.z1 - p.z0) / len;
    const double along = (x - p.x0) * ux + (z - p.z0) * uz;
    const double across = std::abs(-(x - p.x0) * uz + (z - p.z0) * ux);
    const double da = std::max({-along, along - len, 0.0});
    const double dc = std::max(across - p.width * 0.5, 0.0);
    return std::hypot(da, dc);
}

// Index of the platform under (x, z) (within `margin`), or -1.
template <class Range>
[[nodiscard]] int findPlatform(const Range& platforms, double x, double z, double margin = 0.5) noexcept {
    int best = -1;
    double bestDist = margin;
    int i = 0;
    for (const PlatformPiece& p : platforms) {
        const double d = platformDistance(p, x, z);
        if (d <= bestDist) {
            bestDist = d;
            best = i;
        }
        ++i;
    }
    return best;
}

// True if no track axis comes closer than the clearance to any point of the platform.
[[nodiscard]] inline bool platformClear(const rail::TrackNetwork& track, const PlatformPiece& p,
                                        double clearance = kPlatformClearance) {
    const double len = p.length();
    if (len < 1e-9) return false;
    const double ux = (p.x1 - p.x0) / len, uz = (p.z1 - p.z0) / len;
    const int steps = std::max(2, static_cast<int>(std::ceil(len / 2.0)));
    for (int i = 0; i <= steps; ++i) {
        const double t = len * i / steps;
        for (const double side : {-0.5, -0.25, 0.0, 0.25, 0.5}) {
            const double x = p.x0 + ux * t - uz * p.width * side;
            const double z = p.z0 + uz * t + ux * p.width * side;
            if (track.nearest({x, 0.0, z}, clearance - 1e-6)) return false;
        }
    }
    return true;
}

} // namespace te::world
