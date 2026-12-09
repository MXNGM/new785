#pragma once

// Hard-coded test layout until the in-game editor exists: an oval (2 x 300 m
// straights, R = 100 m curves) with a 4 m passing loop (mijanka) on the east straight.

#include "te/rail/track_network.hpp"

namespace game {


// Top of rail above the ground plane (ballast + sleeper + rail).
inline constexpr double kTrackHeight = 0.45;

// Returns the vehicle start position (west straight, facing north).
te::rail::TrackPosition buildDemoTrack(te::rail::TrackNetwork& net);

} // namespace game
