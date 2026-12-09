#pragma once

// Trees of vegetation zones (te::world::VegetationZone): one candidate per cell of a world grid sized by
// the density, jittered by a hash of the cell, so a zone looks random but is the same on every load.
// Candidates keep clear of tracks, platforms, roads and buildings, stay on the station ground and belong
// to the last zone that contains them (density 0 = clearing).

#include "te/rail/track_network.hpp"
#include "te/world/connector.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenery.hpp"

#include <span>
#include <vector>

namespace game {

[[nodiscard]] std::vector<te::world::Tree> zoneTrees(std::span<const te::world::VegetationZone> zones,
                                                     const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                                                     std::span<const te::world::PlatformPiece> platforms,
                                                     std::span<const te::world::Connector> connectors = {});
// Same zones, denser and closer to the tracks: bushes (4x) and grass tufts (20x); a forest band surrounds the ground (40 m).
[[nodiscard]] std::vector<te::world::Tree> zoneBushes(std::span<const te::world::VegetationZone> zones, const te::world::Scenery& scenery,
                                                      const te::rail::TrackNetwork& track,
                                                      std::span<const te::world::PlatformPiece> platforms,
                                                      std::span<const te::world::Connector> connectors = {});
[[nodiscard]] std::vector<te::world::Tree> zoneTufts(std::span<const te::world::VegetationZone> zones, const te::world::Scenery& scenery,
                                                     const te::rail::TrackNetwork& track,
                                                     std::span<const te::world::PlatformPiece> platforms,
                                                     std::span<const te::world::Connector> connectors = {});

} // namespace game
