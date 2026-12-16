#pragma once

// Web map tiles (Web Mercator z/x/y) behind the 785editor generator map: OpenStreetMap standard or Esri satellite.
// Downloaded by one background thread with libcurl, kept on disk (assets/osm/tiles/<source>/z/x/y), decoded with
// stb_image and uploaded as OpenGL textures on the main thread. Only tiles asked for in recent frames are fetched.

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace game {

enum class TileSource : std::uint8_t { Map, Satellite };

class MapTiles {
public:
    explicit MapTiles(std::filesystem::path cacheDir);
    ~MapTiles();
    MapTiles(const MapTiles&) = delete;
    MapTiles& operator=(const MapTiles&) = delete;

    // Once per frame on the GL thread: uploads finished tiles, frees old textures.
    void update();
    // OpenGL texture of the tile, 0 while it loads (it is queued) or when it failed.
    [[nodiscard]] unsigned texture(TileSource source, int z, int x, int y);
    // Same, but never queues a download (for blurred stand-ins from lower zooms).
    [[nodiscard]] unsigned cached(TileSource source, int z, int x, int y) const;
    [[nodiscard]] static int maxZoom(TileSource source) { return source == TileSource::Map ? 19 : 18; }
    [[nodiscard]] static const char* attribution(TileSource source);
    [[nodiscard]] bool busy() const;
    [[nodiscard]] std::string lastError() const;

private:
    enum class State : std::uint8_t { Queued, Ready, Failed };
    struct Entry {
        State state = State::Queued;
        unsigned texture = 0;
        std::uint64_t wanted = 0; // last frame the tile was asked for
    };
    struct Result {
        std::uint64_t key;
        int width = 0, height = 0;
        std::vector<unsigned char> rgba;
    };

    void worker();
    [[nodiscard]] std::filesystem::path cachePath(std::uint64_t key) const;
    [[nodiscard]] static std::string url(std::uint64_t key);

    std::filesystem::path m_dir;
    std::unordered_map<std::uint64_t, Entry> m_entries; // main thread only
    std::uint64_t m_frame = 0;

    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::unordered_map<std::uint64_t, std::uint64_t> m_pending; // key -> wanted frame
    std::uint64_t m_sharedFrame = 0;
    std::deque<Result> m_done;
    std::string m_error;
    bool m_stop = false;
    bool m_working = false;
    std::thread m_thread;
};

} // namespace game
