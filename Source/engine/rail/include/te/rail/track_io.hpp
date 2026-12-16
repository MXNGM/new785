#pragma once

// Binary (de)serialization of a track network: the payload of the tile file's TRCK
// section and of editor undo snapshots. Only control points and topology are stored;
// arc-length tables are rebuilt on load.

#include "te/core/result.hpp"
#include "te/rail/track_network.hpp"

#include <span>
#include <vector>

namespace te::rail {

inline constexpr u32 kTrackFormatVersion = 4; // v2: switch numbers, v3: cant, v4: track numbers and buffer stops (older versions still readable)

[[nodiscard]] std::vector<u8> serializeTrack(const TrackNetwork& track);
[[nodiscard]] Result<TrackNetwork> deserializeTrack(std::span<const u8> bytes);

} // namespace te::rail
