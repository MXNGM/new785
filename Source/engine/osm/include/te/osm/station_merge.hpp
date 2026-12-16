#pragma once

// Regeneration without losing manual edits (M5.6). The editor keeps the generator output it last wrote
// (<station>.stn.gen next to the .stn). On a new generation:
//   manual edits = records of the current .stn that differ from that base (added and removed lines),
//   result       = new generator output, minus the removed records, plus the added ones (appended, so
//                  hand-drawn vegetation zones still win).
// Scenery and platform records merge one line at a time. Track segments merge by geometry (control points to
// 1 cm, either direction): segments deleted by hand stay deleted, segments drawn by hand are added. Joints and
// switches are rebuilt from the current file first (hand edits win), then from the new generation; track
// numbers, buffer stops, start and connectors follow their segments. If the result does not validate, the
// current track is kept whole and the new one is dropped (keptTrack).
// All three inputs go through parseStationFile + formatStationFile first, so number formatting does not matter.

#include "te/core/result.hpp"

#include <string>
#include <string_view>

namespace te::osm {

struct MergeResult {
    std::string text;      // merged station file (formatStationFile layout)
    bool keptTrack = false; // the per-segment merge failed: current track kept whole, new track ignored
    int segmentsAdded = 0;   // segments drawn by hand, carried over
    int segmentsRemoved = 0; // generated segments deleted by hand, deleted again
    int added = 0;         // manual records carried over
    int removed = 0;       // generated records the user deleted, deleted again
};

// Station text in the canonical layout (parse + format).
[[nodiscard]] Result<std::string> canonicalStation(std::string_view text);

[[nodiscard]] Result<MergeResult> mergeRegenerated(std::string_view base, std::string_view current, std::string_view fresh);

} // namespace te::osm
