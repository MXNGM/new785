#pragma once

// Hard-coded test layout until the in-game editor exists: an oval (2 x 300 m
// straights, R = 100 m curves) with a 4 m passing loop (mijanka) on the east straight.

#include "te/rail/track_network.hpp"

#include <cmath>

namespace game {


// Top of rail above the ground plane (ballast + sleeper + rail).
inline constexpr double kTrackHeight = 0.45;

// Turns v about the vertical axis (+ = from +X towards +Z, clockwise seen from above).
inline glm::dvec3 rotateFlat(const glm::dvec3& v, double angleDeg) {
    const double a = angleDeg * 0.017453292519943295, c = std::cos(a), s = std::sin(a);
    return {v.x * c - v.z * s, v.y, v.x * s + v.z * c};
}

// Returns the vehicle start position (west straight, facing north).
te::rail::TrackPosition buildDemoTrack(te::rail::TrackNetwork& net);

} // namespace game
