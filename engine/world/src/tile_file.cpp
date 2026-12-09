#include "te/world/tile_file.hpp"

#include "te/core/binary_io.hpp"
#include "te/rail/track_io.hpp"

#include <format>
#include <fstream>

namespace te::world {
namespace {
constexpr u32 fourCC(char a, char b, char c, char d) {
    return static_cast<u32>(a) | (static_cast<u32>(b) << 8) | (static_cast<u32>(c) << 16) |
           (static_cast<u32>(d) << 24);
}
constexpr u32 kMagic = fourCC('7', '8', '5', 'T');
constexpr u32 kSectionTrack = fourCC('T', 'R', 'C', 'K');
constexpr u32 kSectionPlatforms = fourCC('P', 'L', 'A', 'T');
constexpr u32 kPlatformsVersion = 1;
} // namespace

std::vector<u8> encodeTile(const TileData& tile) {
    ByteWriter w;
    w.write(kMagic);
    w.write(kTileFileVersion);
    w.write(u32{2}); // section count
    const std::vector<u8> track = rail::serializeTrack(tile.track);
    w.write(kSectionTrack);
    w.write(rail::kTrackFormatVersion);
    w.write(static_cast<u64>(track.size()));
    w.writeBytes(track);
    ByteWriter pw;
    pw.write(static_cast<u32>(tile.platforms.size()));
    for (const PlatformPiece& p : tile.platforms) {
        pw.write(p.x0);
        pw.write(p.z0);
        pw.write(p.x1);
        pw.write(p.z1);
        pw.write(p.width);
        pw.write(p.height);
    }
    const std::vector<u8> plat = pw.take();
    w.write(kSectionPlatforms);
    w.write(kPlatformsVersion);
    w.write(static_cast<u64>(plat.size()));
    w.writeBytes(plat);
    return w.take();
}

Result<TileData> decodeTile(std::span<const u8> bytes) {
    ByteReader r(bytes);
    const u32 magic = r.read<u32>();
    const u32 version = r.read<u32>();
    const u32 sections = r.read<u32>();
    if (!r.ok() || magic != kMagic) return Error{"tile: not a 785T file"};
    if (version > kTileFileVersion) return Error{std::format("tile: file version {} is newer than supported", version)};
    TileData tile;
    bool hasTrack = false;
    for (u32 i = 0; i < sections; ++i) {
        const u32 id = r.read<u32>();
        (void)r.read<u32>(); // section version (each payload checks its own)
        const u64 size = r.read<u64>();
        const auto payload = r.readBytes(static_cast<usize>(size));
        if (!r.ok()) return Error{"tile: truncated section"};
        if (id == kSectionTrack) {
            auto track = rail::deserializeTrack(payload);
            if (!track) return track.error();
            tile.track = std::move(track).value();
            hasTrack = true;
        }
        if (id == kSectionPlatforms) {
            ByteReader pr(payload);
            const u32 count = pr.read<u32>();
            if (!pr.ok() || count > (1u << 20)) return Error{"tile: bad platform count"};
            for (u32 k = 0; k < count; ++k) {
                PlatformPiece p;
                p.x0 = pr.read<f64>();
                p.z0 = pr.read<f64>();
                p.x1 = pr.read<f64>();
                p.z1 = pr.read<f64>();
                p.width = pr.read<f64>();
                p.height = pr.read<f64>();
                if (!pr.ok()) return Error{"tile: truncated platform data"};
                tile.platforms.push_back(p);
            }
        }
        // Unknown sections are skipped.
    }
    if (!hasTrack) return Error{"tile: no track section"};
    return tile;
}

Result<bool> saveTile(const std::filesystem::path& path, const TileData& tile) {
    const std::vector<u8> bytes = encodeTile(tile);
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    // Write to a temp file and rename, so a crash never leaves a half-written map.
    const auto tmp = std::filesystem::path(path).concat(".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) return Error{"Cannot write " + tmp.string()};
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) return Error{"Cannot replace " + path.string() + ": " + ec.message()};
    return true;
}

Result<TileData> loadTile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return Error{"Cannot open " + path.string()};
    const auto size = static_cast<usize>(in.tellg());
    std::vector<u8> bytes(size);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    auto tile = decodeTile(bytes);
    if (!tile) return Error{path.string() + ": " + tile.error().message};
    return tile;
}

} // namespace te::world
