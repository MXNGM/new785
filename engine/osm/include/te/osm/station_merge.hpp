#pragma once

// Regeneration without losing manual edits (M5.6). The editor keeps the generator output it last wrote
// (<station>.stn.gen next to the .stn). On a new generation:
//   manual edits = records of the current .stn that differ from that base (added and removed lines),
//   result       = new generator output, minus the removed records, plus the added ones (appended, so
//                  hand-drawn vegetation zones still win).
// Scenery and platform records merge one line at a time. Track records (s, j, w, t, b, start, c) refer to each
// other by index, so they merge as one block: tracks edited by hand are kept whole and the new track is dropped.
// All three inputs go through parseStationFile + formatStationFile first, so number formatting does not matter.

#include "te/core/result.hpp"

#include <string>
#include <string_view>

namespace te::osm {

struct MergeResult {
    std::string text;      // merged station file (formatStationFile layout)
    bool keptTrack = false; // the current track differs from the base: kept, new track ignored
    int added = 0;         // manual records carried over
    int removed = 0;       // generated records the user deleted, deleted again
};

// Station text in the canonical layout (parse + format).
[[nodiscard]] Result<std::string> canonicalStation(std::string_view text);

[[nodiscard]] Result<MergeResult> mergeRegenerated(std::string_view base, std::string_view current, std::string_view fresh);

} // namespace te::osm
