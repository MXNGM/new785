#pragma once

// Tile file ("785T"): binary, chunked, versioned. Layout:
//   magic "785T" | u32 version | u32 sectionCount | sections...
//   section: u32 fourcc | u32 sectionVersion | u64 size | payload
// Readers skip unknown sections, so new data can be added without breaking old builds.
// Sections: TRCK (track network, see te/rail/track_io.hpp), PLAT (platforms: u32 count, 6 f64 each).

#include "te/core/result.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/platform.hpp"

#include <filesystem>
#include <span>
#include <vector>

namespace te::world {

inline constexpr u32 kTileFileVersion = 1;

struct TileData {
    rail::TrackNetwork track;
    std::vector<PlatformPiece> platforms;
};

[[nodiscard]] std::vector<u8> encodeTile(const TileData& tile);
[[nodiscard]] Result<TileData> decodeTile(std::span<const u8> bytes);

[[nodiscard]] Result<bool> saveTile(const std::filesystem::path& path, const TileData& tile);
[[nodiscard]] Result<TileData> loadTile(const std::filesystem::path& path);

} // namespace te::world
