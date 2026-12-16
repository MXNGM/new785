#include "map_tiles.hpp"

#include <curl/curl.h>
#include <glad/gl.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>

namespace game {
namespace {

constexpr std::uint64_t kStale = 90;     // frames a queued tile may wait without being asked for again
constexpr std::size_t kKeepTextures = 384;
constexpr int kUploadsPerFrame = 8;

std::uint64_t makeKey(TileSource s, int z, int x, int y) {
    return (static_cast<std::uint64_t>(s) << 63) | (static_cast<std::uint64_t>(z & 31) << 58) |
           (static_cast<std::uint64_t>(x & 0x1FFFFFFF) << 29) | static_cast<std::uint64_t>(y & 0x1FFFFFFF);
}
TileSource keySource(std::uint64_t k) { return static_cast<TileSource>(k >> 63); }
int keyZ(std::uint64_t k) { return static_cast<int>((k >> 58) & 31); }
int keyX(std::uint64_t k) { return static_cast<int>((k >> 29) & 0x1FFFFFFF); }
int keyY(std::uint64_t k) { return static_cast<int>(k & 0x1FFFFFFF); }

size_t onData(char* data, size_t size, size_t count, void* user) {
    auto* out = static_cast<std::string*>(user);
    out->append(data, size * count);
    return size * count;
}

} // namespace

MapTiles::MapTiles(std::filesystem::path cacheDir) : m_dir(std::move(cacheDir)) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    m_thread = std::thread([this] { worker(); });
}

MapTiles::~MapTiles() {
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable()) m_thread.join();
    for (auto& [key, e] : m_entries) {
        if (e.texture != 0) glDeleteTextures(1, &e.texture);
    }
    curl_global_cleanup();
}

const char* MapTiles::attribution(TileSource source) {
    return source == TileSource::Map ? "© OpenStreetMap" : "Esri, Maxar, Earthstar Geographics";
}

std::string MapTiles::url(std::uint64_t key) {
    const int z = keyZ(key), x = keyX(key), y = keyY(key);
    if (keySource(key) == TileSource::Map) return std::format("https://tile.openstreetmap.org/{}/{}/{}.png", z, x, y);
    return std::format("https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{}/{}/{}", z, y, x);
}

std::filesystem::path MapTiles::cachePath(std::uint64_t key) const {
    const bool map = keySource(key) == TileSource::Map;
    return m_dir / (map ? "osm" : "satellite") / std::to_string(keyZ(key)) / std::to_string(keyX(key)) /
           (std::to_string(keyY(key)) + (map ? ".png" : ".jpg"));
}

bool MapTiles::busy() const {
    std::lock_guard lock(m_mutex);
    return m_working || !m_pending.empty();
}

std::string MapTiles::lastError() const {
    std::lock_guard lock(m_mutex);
    return m_error;
}

unsigned MapTiles::texture(TileSource source, int z, int x, int y) {
    const int n = 1 << z;
    if (z < 0 || z > maxZoom(source) || x < 0 || y < 0 || x >= n || y >= n) return 0;
    const std::uint64_t key = makeKey(source, z, x, y);
    auto [it, fresh] = m_entries.try_emplace(key);
    Entry& e = it->second;
    e.wanted = m_frame;
    if (e.state == State::Queued) {
        {
            std::lock_guard lock(m_mutex);
            m_pending[key] = m_frame;
        }
        if (fresh) m_wake.notify_one();
    }
    return e.state == State::Ready ? e.texture : 0;
}

unsigned MapTiles::cached(TileSource source, int z, int x, int y) const {
    if (z < 0 || x < 0 || y < 0) return 0;
    const auto it = m_entries.find(makeKey(source, z, x, y));
    return it != m_entries.end() && it->second.state == State::Ready ? it->second.texture : 0;
}

void MapTiles::update() {
    ++m_frame;
    std::vector<Result> done;
    {
        std::lock_guard lock(m_mutex);
        m_sharedFrame = m_frame;
        for (int i = 0; i < kUploadsPerFrame && !m_done.empty(); ++i) {
            done.push_back(std::move(m_done.front()));
            m_done.pop_front();
        }
    }
    for (Result& r : done) {
        const auto it = m_entries.find(r.key);
        if (it == m_entries.end()) continue;
        if (r.width < 0) {
            m_entries.erase(it);
            continue;
        }
        Entry& e = it->second;
        if (r.rgba.empty()) {
            e.state = State::Failed;
            continue;
        }
        glGenTextures(1, &e.texture);
        glBindTexture(GL_TEXTURE_2D, e.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, r.width, r.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, r.rgba.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        e.state = State::Ready;
    }
    std::size_t ready = 0;
    for (const auto& [key, e] : m_entries) ready += e.state == State::Ready ? 1 : 0;
    if (ready > kKeepTextures) {
        std::vector<std::pair<std::uint64_t, std::uint64_t>> old;
        for (const auto& [key, e] : m_entries) {
            if (e.state == State::Ready && e.wanted + 2 < m_frame) old.emplace_back(e.wanted, key);
        }
        std::sort(old.begin(), old.end());
        for (std::size_t i = 0; i < old.size() && ready > kKeepTextures; ++i, --ready) {
            Entry& e = m_entries[old[i].second];
            glDeleteTextures(1, &e.texture);
            m_entries.erase(old[i].second);
        }
    }
}

void MapTiles::worker() {
    CURL* curl = curl_easy_init();
    for (;;) {
        std::uint64_t key = 0;
        {
            std::unique_lock lock(m_mutex);
            m_working = false;
            m_wake.wait(lock, [&] { return m_stop || !m_pending.empty(); });
            if (m_stop) break;
            for (auto it = m_pending.begin(); it != m_pending.end();) {
                if (it->second + kStale < m_sharedFrame) {
                    m_done.push_back({it->first, -1, -1, {}});
                    it = m_pending.erase(it);
                } else {
                    ++it;
                }
            }
            if (m_pending.empty()) continue;
            const auto best = std::max_element(m_pending.begin(), m_pending.end(),
                                               [](const auto& a, const auto& b) { return a.second < b.second; });
            key = best->first;
            m_pending.erase(best);
            m_working = true;
        }
        std::string bytes;
        std::string error;
        const std::filesystem::path file = cachePath(key);
        std::error_code ec;
        if (std::filesystem::is_regular_file(file, ec)) {
            std::ifstream in(file, std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        } else if (curl) {
            const std::string address = url(key);
            curl_easy_reset(curl);
            curl_easy_setopt(curl, CURLOPT_URL, address.c_str());
            curl_easy_setopt(curl, CURLOPT_USERAGENT, "785editor/0.1 (railway simulator station editor)");
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
            curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT));
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &bytes);
            const CURLcode rc = curl_easy_perform(curl);
            long status = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            if (rc != CURLE_OK) {
                error = curl_easy_strerror(rc);
                bytes.clear();
            } else if (status != 200) {
                error = std::format("HTTP {}", status);
                bytes.clear();
            } else if (!bytes.empty()) {
                std::filesystem::create_directories(file.parent_path(), ec);
                std::ofstream out(file, std::ios::binary);
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            }
        }
        Result r{key, 0, 0, {}};
        if (!bytes.empty()) {
            int channels = 0;
            unsigned char* px = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()),
                                                      &r.width, &r.height, &channels, 4);
            if (px) {
                r.rgba.assign(px, px + static_cast<std::size_t>(r.width) * static_cast<std::size_t>(r.height) * 4);
                stbi_image_free(px);
            } else {
                error = "zły plik kafelka";
                std::filesystem::remove(file, ec);
            }
        }
        std::lock_guard lock(m_mutex);
        if (!error.empty()) m_error = error;
        m_done.push_back(std::move(r));
    }
    if (curl) curl_easy_cleanup(curl);
}

} // namespace game
