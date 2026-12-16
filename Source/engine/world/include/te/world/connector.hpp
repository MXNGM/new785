#pragma once

// Connector (M5): every exit of a station tile ends with one. A connector is 1 or 2 straight
// parallel tracks of fixed length and spacing, plus a flat strip of ground without scenery, so any two
// connectors of the same type fit each other (tiles are joined in M6).

#include "te/rail/track_network.hpp"

#include <array>
#include <string>

namespace te::world {

inline constexpr double kConnectorLength = 50.0;     // straight track [m]
inline constexpr double kConnectorSpacing = 4.0;     // track axis spacing, Dz.U. 2014 poz. 867 par. 30 ust. 2 [m]
inline constexpr double kConnectorStripWidth = 30.0; // flat ground strip without scenery [m]

struct Connector {
    std::string name; // direction, e.g. "Dabrowa Gornicza"
    int tracks = 1;   // 1 or 2
    std::array<rail::EndRef, 2> ends{}; // outer free end of each track, left to right looking outwards
};

// Empty if the connector matches the standard: each track a straight segment kConnectorLength long
// with a free outer end; two tracks parallel at kConnectorSpacing, outer ends aligned, left to right.
[[nodiscard]] std::string validateConnector(const rail::TrackNetwork& net, const Connector& connector);

} // namespace te::world
