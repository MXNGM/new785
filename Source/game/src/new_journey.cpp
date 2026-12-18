#include "new_journey.hpp"

#include "ui_theme.hpp"

#include "te/assets/model785.hpp"
#include "te/world/station_file.hpp"
#include "te/world/world_file.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <format>
#include <mutex>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <thread>

namespace game {

struct Silhouette {
    struct Run {
        std::uint16_t x0, x1;
        std::uint8_t level;
    };
    int w = 0, h = 0;
    std::vector<std::vector<Run>> rows; // top row first
    bool ok = false;
};

class SilhouetteCache {
public:
    ~SilhouetteCache() {
        {
            const std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    void setDir(std::filesystem::path dir) {
        const std::lock_guard lock(m_mutex);
        m_dir = std::move(dir);
        m_done.clear();
        m_queued.clear();
    }

    const Silhouette* get(const std::string& id) {
        std::unique_lock lock(m_mutex);
        const auto it = m_done.find(id);
        if (it != m_done.end()) return it->second.get();
        if (m_queued.insert(id).second) {
            m_queue.push_back(id);
            if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
            lock.unlock();
            m_cv.notify_one();
        }
        return nullptr;
    }

private:
    static Silhouette build(const std::filesystem::path& file) {
        Silhouette out;
        auto m = te::assets::loadModel785(file);
        if (!m) return out;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const te::assets::Model785Part& p : m.value().parts) {
            if (p.group != te::assets::kExterior) continue;
            for (const te::assets::MeshVertex& v : p.mesh.vertices) {
                lo = glm::min(lo, v.position);
                hi = glm::max(hi, v.position);
            }
        }
        if (!(hi.z > lo.z) || !(hi.y > lo.y)) return out;
        constexpr int kW = 160;
        const float ppm = static_cast<float>(kW - 1) / (hi.z - lo.z);
        const int h = std::clamp(static_cast<int>(std::ceil((hi.y - lo.y) * ppm)) + 1, 4, 64);
        out.w = kW;
        out.h = h;
        std::vector<float> depth(static_cast<std::size_t>(kW) * static_cast<std::size_t>(h), -1e30f);
        std::vector<std::uint8_t> level(depth.size(), 0);
        for (const te::assets::Model785Part& p : m.value().parts) {
            if (p.group != te::assets::kExterior) continue;
            const auto& vs = p.mesh.vertices;
            for (std::size_t i = 0; i + 2 < p.mesh.indices.size(); i += 3) {
                const glm::vec3 a = vs[p.mesh.indices[i]].position, b = vs[p.mesh.indices[i + 1]].position, c = vs[p.mesh.indices[i + 2]].position;
                const glm::vec3 n = glm::cross(b - a, c - a);
                const float nl = glm::length(n);
                const float shade = nl > 1e-9f ? std::abs(n.x) / nl : 0.f;
                const int lvl = 1 + std::min(3, static_cast<int>(shade * 4.f));
                const glm::vec2 pa((a.z - lo.z) * ppm, (hi.y - a.y) * ppm), pb((b.z - lo.z) * ppm, (hi.y - b.y) * ppm), pc((c.z - lo.z) * ppm, (hi.y - c.y) * ppm);
                const float minX = std::min({pa.x, pb.x, pc.x}), maxX = std::max({pa.x, pb.x, pc.x});
                const float minY = std::min({pa.y, pb.y, pc.y}), maxY = std::max({pa.y, pb.y, pc.y});
                const float det = (pb.y - pc.y) * (pa.x - pc.x) + (pc.x - pb.x) * (pa.y - pc.y);
                const bool degenerate = std::abs(det) < 1e-6f;
                for (int y = std::max(0, static_cast<int>(std::floor(minY))); y <= std::min(h - 1, static_cast<int>(std::floor(maxY))); ++y) {
                    for (int x = std::max(0, static_cast<int>(std::floor(minX))); x <= std::min(kW - 1, static_cast<int>(std::floor(maxX))); ++x) {
                        const glm::vec2 q(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                        float depthHere = (a.x + b.x + c.x) / 3.f;
                        if (!degenerate) {
                            const float l1 = ((pb.y - pc.y) * (q.x - pc.x) + (pc.x - pb.x) * (q.y - pc.y)) / det;
                            const float l2 = ((pc.y - pa.y) * (q.x - pc.x) + (pa.x - pc.x) * (q.y - pc.y)) / det;
                            const float l3 = 1.f - l1 - l2;
                            if (l1 < -0.02f || l2 < -0.02f || l3 < -0.02f) continue;
                            depthHere = l1 * a.x + l2 * b.x + l3 * c.x;
                        }
                        const std::size_t k = static_cast<std::size_t>(y) * kW + static_cast<std::size_t>(x);
                        if (depthHere > depth[k]) {
                            depth[k] = depthHere;
                            level[k] = static_cast<std::uint8_t>(lvl);
                        }
                    }
                }
            }
        }
        out.rows.resize(static_cast<std::size_t>(h));
        for (int y = 0; y < h; ++y) {
            int x = 0;
            while (x < kW) {
                const std::uint8_t l = level[static_cast<std::size_t>(y) * kW + static_cast<std::size_t>(x)];
                int e = x;
                while (e + 1 < kW && level[static_cast<std::size_t>(y) * kW + static_cast<std::size_t>(e) + 1] == l) ++e;
                if (l != 0) out.rows[static_cast<std::size_t>(y)].push_back({static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(e), l});
                x = e + 1;
            }
        }
        out.ok = true;
        return out;
    }

    void run() {
        for (;;) {
            std::string id;
            std::filesystem::path dir;
            {
                std::unique_lock lock(m_mutex);
                m_cv.wait(lock, [&] { return m_stop || !m_queue.empty(); });
                if (m_stop) return;
                id = std::move(m_queue.front());
                m_queue.pop_front();
                dir = m_dir;
            }
            auto sil = std::make_unique<Silhouette>(build(dir / id / "model" / "model.785m"));
            const std::lock_guard lock(m_mutex);
            m_done[id] = std::move(sil);
        }
    }

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_thread;
    std::deque<std::string> m_queue;
    std::set<std::string> m_queued;
    std::map<std::string, std::unique_ptr<Silhouette>> m_done;
    std::filesystem::path m_dir;
    bool m_stop = false;
};

namespace {

constexpr ImU32 kMapBg = IM_COL32(8, 22, 44, 255);
constexpr ImU32 kTrack = IM_COL32(154, 160, 166, 255);
constexpr ImU32 kPlatform = IM_COL32(70, 80, 94, 255);
constexpr ImU32 kWagon = IM_COL32(244, 244, 239, 255);
constexpr ImU32 kPreview = IM_COL32(242, 194, 0, 120);
constexpr ImU32 kCard = IM_COL32(18, 48, 90, 255);
constexpr ImU32 kCardHot = IM_COL32(28, 66, 118, 255);
constexpr const char* kStepNames[3] = {"DOKĄD", "CZYM", "JAK"};

glm::dvec2 xz(const glm::dvec3& p) { return {p.x, p.z}; }

double pointSegment(const glm::dvec2& p, const glm::dvec2& a, const glm::dvec2& b) {
    const glm::dvec2 ab = b - a;
    const double l2 = glm::dot(ab, ab);
    const double t = l2 < 1e-12 ? 0.0 : std::clamp(glm::dot(p - a, ab) / l2, 0.0, 1.0);
    return glm::length(p - (a + ab * t));
}

double cross2(const glm::dvec2& a, const glm::dvec2& b) { return a.x * b.y - a.y * b.x; }

double segmentDistance(const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& c, const glm::dvec2& d) {
    const double d1 = cross2(b - a, c - a), d2 = cross2(b - a, d - a), d3 = cross2(d - c, a - c), d4 = cross2(d - c, b - c);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) return 0.0;
    return std::min({pointSegment(a, c, d), pointSegment(b, c, d), pointSegment(c, a, b), pointSegment(d, a, b)});
}


std::string decimal(double v, int digits) {
    std::string s = std::format("{:.{}f}", v, digits);
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

float ease(float t) {
    t = std::clamp(t, 0.f, 1.f);
    const float u = 1.f - t;
    return 1.f - u * u * u;
}

ImU32 fade(ImU32 c, float a) {
    const ImU32 alpha = static_cast<ImU32>(static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.f, 1.f));
    return (c & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
}

ImU32 scaled(ImU32 c, float f) {
    auto ch = [&](int shift) { return static_cast<ImU32>(std::clamp(static_cast<float>((c >> shift) & 0xFF) * f, 0.f, 255.f)); };
    return (c & IM_COL32_A_MASK) | (ch(IM_COL32_R_SHIFT) << IM_COL32_R_SHIFT) | (ch(IM_COL32_G_SHIFT) << IM_COL32_G_SHIFT) | (ch(IM_COL32_B_SHIFT) << IM_COL32_B_SHIFT);
}

float textWidth(float size, const char* t) { return ui::displayFont()->CalcTextSizeA(size, FLT_MAX, 0.f, t).x; }

void text(ImDrawList* dl, float size, ImVec2 p, ImU32 c, const std::string& t) { dl->AddText(ui::displayFont(), size, p, c, t.c_str()); }

void smallText(ImDrawList* dl, ImVec2 p, ImU32 c, const std::string& t) { dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), p, c, t.c_str()); }

std::string fitText(float size, const std::string& t, float maxWidth) {
    if (textWidth(size, t.c_str()) <= maxWidth) return t;
    std::string s = t;
    while (!s.empty() && textWidth(size, (s + "...").c_str()) > maxWidth) {
        std::size_t cut = s.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
        s.resize(cut);
    }
    return s + "...";
}

std::string lowerCase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void frontArrow(ImDrawList* dl, glm::vec2 front, glm::vec2 back, ImU32 color) {
    glm::vec2 d = front - back;
    if (glm::length(d) < 1e-3f) return;
    d = glm::normalize(d);
    const glm::vec2 side(-d.y, d.x);
    const glm::vec2 tip = front + d * 16.f;
    const glm::vec2 base = front + d * 3.f;
    dl->AddTriangleFilled({tip.x, tip.y}, {base.x + side.x * 7.f, base.y + side.y * 7.f}, {base.x - side.x * 7.f, base.y - side.y * 7.f}, color);
}

void drawSilhouette(ImDrawList* dl, const Silhouette* sil, ImVec2 origin, float width, float maxHeight, ImU32 base, float alpha, bool bottomAlign) {
    if (!sil || !sil->ok) {
        dl->AddRectFilled({origin.x, origin.y + maxHeight * 0.4f}, {origin.x + width, origin.y + maxHeight * 0.8f}, fade(IM_COL32(244, 244, 239, 18), alpha));
        return;
    }
    float sx = width / static_cast<float>(sil->w);
    if (static_cast<float>(sil->h) * sx > maxHeight) sx = maxHeight / static_cast<float>(sil->h);
    const float drawW = sx * static_cast<float>(sil->w);
    const float drawH = sx * static_cast<float>(sil->h);
    const float ox = origin.x + (width - drawW) * 0.5f;
    const float oy = origin.y + (bottomAlign ? maxHeight - drawH : (maxHeight - drawH) * 0.5f);
    static constexpr float kShade[5] = {0.f, 0.34f, 0.55f, 0.78f, 1.f};
    for (int y = 0; y < sil->h; ++y) {
        for (const Silhouette::Run& r : sil->rows[static_cast<std::size_t>(y)]) {
            dl->AddRectFilled({ox + sx * r.x0, oy + sx * static_cast<float>(y)}, {ox + sx * static_cast<float>(r.x1 + 1), oy + sx * static_cast<float>(y + 1) + 0.5f},
                              fade(scaled(base, kShade[r.level]), alpha));
        }
    }
}

} // namespace

namespace {

namespace fs = std::filesystem;

std::shared_ptr<JourneyFull> loadFull(const std::string& key, const std::vector<LauncherStation>& stations, const std::vector<LauncherStation>& worlds) {
    auto out = std::make_shared<JourneyFull>();
    JourneyFull& st = *out;
    const bool world = key.starts_with("w:");
    const std::string stem = world ? key.substr(2) : key;
    const auto& items = world ? worlds : stations;
    const auto it = std::find_if(items.begin(), items.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    if (it == items.end()) {
        st.error = world ? "Nie ma tego świata." : "Nie ma tej stacji.";
        return out;
    }
    std::vector<te::world::Connector> connectors;
    if (world) {
        auto w = te::world::loadWorldFile(it->file);
        if (!w) {
            st.error = w.error().message;
            return out;
        }
        std::vector<te::world::StationFile> files;
        for (const te::world::WorldTile& t : w.value().tiles) {
            const auto sf = std::find_if(stations.begin(), stations.end(), [&](const LauncherStation& s) { return s.stem == t.station; });
            if (sf == stations.end()) {
                st.error = "Brak stacji " + t.station + ".";
                return out;
            }
            auto f = te::world::loadStationFile(sf->file);
            if (!f) {
                st.error = f.error().message;
                return out;
            }
            files.push_back(std::move(f).value());
        }
        auto aw = te::world::assembleWorld(w.value(), std::move(files));
        if (!aw) {
            st.error = aw.error().message;
            return out;
        }
        st.net = std::move(aw.value().net);
        st.start = aw.value().start;
        st.platforms = std::move(aw.value().platforms);
        connectors = std::move(aw.value().openConnectors);
        st.tiles = static_cast<int>(aw.value().tiles.size());
    } else {
        auto file = te::world::loadStationFile(it->file);
        if (!file) {
            st.error = file.error().message;
            return out;
        }
        te::world::StationFile& f = file.value();
        st.net = std::move(f.net);
        st.start = f.start;
        st.platforms = std::move(f.platforms);
        connectors = std::move(f.connectors);
    }
    glm::dvec2 lo{1e30}, hi{-1e30};
    double length = 0.0;
    for (const te::rail::TrackSegment& seg : st.net.segments()) {
        const double len = seg.curve.length();
        length += len;
        auto& line = st.lines.emplace_back();
        const int n = seg.curve.isStraight() ? 1 : std::max(2, static_cast<int>(len / 4.0));
        for (int i = 0; i <= n; ++i) {
            const glm::dvec2 p = xz(seg.curve.position(len * i / n));
            line.push_back(p);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    }
    st.lo = lo;
    st.hi = hi;
    st.trackKm = length / 1000.0;
    if (!st.net.segments().empty()) st.gauge = st.net.segment(0).gauge;
    st.switches = static_cast<int>(std::count_if(st.net.nodes().begin(), st.net.nodes().end(),
                                                 [](const te::rail::TrackNode& n) { return n.kind == te::rail::NodeKind::Switch; }));
    for (const te::world::PlatformPiece& p : st.platforms) st.platformM += p.length();
    std::vector<std::string> exits;
    for (const te::world::Connector& c : connectors) {
        if (std::find(exits.begin(), exits.end(), c.name) == exits.end()) exits.push_back(c.name);
    }
    for (const std::string& e : exits) st.exits += (st.exits.empty() ? "" : ", ") + e;
    return out;
}

template <class T>
void put(std::ofstream& f, const T& v) {
    f.write(reinterpret_cast<const char*>(&v), sizeof(T));
}
void putString(std::ofstream& f, const std::string& s) {
    put<std::uint32_t>(f, static_cast<std::uint32_t>(s.size()));
    f.write(s.data(), static_cast<std::streamsize>(s.size()));
}
template <class T>
bool get(std::ifstream& f, T& v) {
    f.read(reinterpret_cast<char*>(&v), sizeof(T));
    return static_cast<bool>(f);
}
bool getString(std::ifstream& f, std::string& s) {
    std::uint32_t n = 0;
    if (!get(f, n) || n > (1u << 20)) return false;
    s.resize(n);
    f.read(s.data(), n);
    return static_cast<bool>(f);
}

constexpr std::uint32_t kPreviewMagic = 0x32565031; // "1PV2"

void writePreview(const fs::path& path, std::int64_t stamp, const JourneyView& v) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += ".part";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!f) return;
        put(f, kPreviewMagic);
        put(f, stamp);
        putString(f, v.error);
        put(f, v.lo.x), put(f, v.lo.y), put(f, v.hi.x), put(f, v.hi.y);
        put(f, v.gauge), put(f, v.trackKm), put(f, v.platformM);
        put<std::int32_t>(f, v.switches), put<std::int32_t>(f, v.tiles);
        putString(f, v.exits);
        put<std::uint32_t>(f, static_cast<std::uint32_t>(v.lines.size()));
        for (const auto& line : v.lines) {
            put<std::uint32_t>(f, static_cast<std::uint32_t>(line.size()));
            for (const glm::dvec2& p : line) put(f, p.x), put(f, p.y);
        }
        put<std::uint32_t>(f, static_cast<std::uint32_t>(v.platforms.size()));
        for (const te::world::PlatformPiece& p : v.platforms) put(f, p.x0), put(f, p.z0), put(f, p.x1), put(f, p.z1), put(f, p.width), put(f, p.height);
        if (!f) return;
    }
    fs::rename(tmp, path, ec);
}

bool readPreview(const fs::path& path, std::int64_t stamp, JourneyView& v) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::uint32_t magic = 0;
    std::int64_t fileStamp = 0;
    if (!get(f, magic) || magic != kPreviewMagic || !get(f, fileStamp) || fileStamp != stamp) return false;
    std::int32_t sw = 0, tl = 0;
    std::uint32_t nl = 0, np = 0;
    if (!getString(f, v.error) || !get(f, v.lo.x) || !get(f, v.lo.y) || !get(f, v.hi.x) || !get(f, v.hi.y) || !get(f, v.gauge) || !get(f, v.trackKm) ||
        !get(f, v.platformM) || !get(f, sw) || !get(f, tl) || !getString(f, v.exits) || !get(f, nl) || nl > (1u << 22))
        return false;
    v.switches = sw;
    v.tiles = tl;
    v.lines.resize(nl);
    for (auto& line : v.lines) {
        std::uint32_t n = 0;
        if (!get(f, n) || n > (1u << 22)) return false;
        line.resize(n);
        for (glm::dvec2& p : line) {
            if (!get(f, p.x) || !get(f, p.y)) return false;
        }
    }
    if (!get(f, np) || np > (1u << 22)) return false;
    v.platforms.resize(np);
    for (te::world::PlatformPiece& p : v.platforms) {
        if (!get(f, p.x0) || !get(f, p.z0) || !get(f, p.x1) || !get(f, p.z1) || !get(f, p.width) || !get(f, p.height)) return false;
    }
    return true;
}

std::int64_t fileStamp(const fs::path& p) {
    std::error_code ec;
    const auto t = fs::last_write_time(p, ec);
    return ec ? 0 : static_cast<std::int64_t>(t.time_since_epoch().count());
}

} // namespace

// Loads the picker data in the background: vector previews (disk cache) for the lists, the full network for the chosen station.
class JourneyLoader {
public:
    ~JourneyLoader() {
        {
            const std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    void setSources(std::vector<LauncherStation> stations, std::vector<LauncherStation> worlds) {
        const std::lock_guard lock(m_mutex);
        m_stations = std::move(stations);
        m_worlds = std::move(worlds);
        ++m_generation;
        m_viewQ.clear();
        m_fullQ.clear();
        m_queuedViews.clear();
        m_queuedFull.clear();
        m_views.clear();
        m_fulls.clear();
    }
    void setCacheDir(fs::path dir) {
        const std::lock_guard lock(m_mutex);
        m_cache = std::move(dir);
    }

    const JourneyView* view(const std::string& key) {
        std::unique_lock lock(m_mutex);
        const auto it = m_views.find(key);
        if (it != m_views.end()) return it->second.get();
        if (m_queuedViews.insert(key).second) {
            m_viewQ.push_back(key);
            startLocked();
            lock.unlock();
            m_cv.notify_one();
        }
        return nullptr;
    }
    void want(const std::string& key) {
        std::unique_lock lock(m_mutex);
        m_wanted = key;
        if (m_fulls.contains(key)) return;
        if (m_queuedFull.insert(key).second) {
            m_fullQ.push_back(key);
            startLocked();
            lock.unlock();
            m_cv.notify_one();
        }
    }
    std::shared_ptr<const JourneyFull> full(const std::string& key) {
        const std::lock_guard lock(m_mutex);
        const auto it = m_fulls.find(key);
        return it == m_fulls.end() ? nullptr : it->second;
    }

private:
    void startLocked() {
        if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
    }

    std::int64_t stampOf(const std::string& key, const std::vector<LauncherStation>& stations, const std::vector<LauncherStation>& worlds) const {
        const bool world = key.starts_with("w:");
        const std::string stem = world ? key.substr(2) : key;
        const auto& items = world ? worlds : stations;
        const auto it = std::find_if(items.begin(), items.end(), [&](const LauncherStation& s) { return s.stem == stem; });
        if (it == items.end()) return 0;
        std::int64_t stamp = fileStamp(it->file);
        if (world) {
            for (const LauncherStation& s : stations) stamp += fileStamp(s.file) / 7;
        }
        return stamp;
    }

    void run() {
        for (;;) {
            std::string key;
            bool wantFull = false;
            std::vector<LauncherStation> stations, worlds;
            fs::path cache;
            std::uint64_t generation = 0;
            {
                std::unique_lock lock(m_mutex);
                m_cv.wait(lock, [&] { return m_stop || !m_viewQ.empty() || !m_fullQ.empty(); });
                if (m_stop) return;
                while (!m_fullQ.empty()) {
                    std::string k = std::move(m_fullQ.back());
                    m_fullQ.pop_back();
                    m_queuedFull.erase(k);
                    if (k == m_wanted && !m_fulls.contains(k)) {
                        key = std::move(k);
                        wantFull = true;
                        break;
                    }
                }
                if (!wantFull) {
                    if (m_viewQ.empty()) continue;
                    key = std::move(m_viewQ.front());
                    m_viewQ.pop_front();
                }
                stations = m_stations;
                worlds = m_worlds;
                cache = m_cache;
                generation = m_generation;
            }
            const std::string fileName = std::string(key.starts_with("w:") ? "w_" : "s_") + (key.starts_with("w:") ? key.substr(2) : key) + ".pv";
            const std::int64_t stamp = stampOf(key, stations, worlds);
            auto view = std::make_unique<JourneyView>();
            std::shared_ptr<JourneyFull> fullInfo;
            const bool cached = !cache.empty() && stamp != 0 && readPreview(cache / fileName, stamp, *view);
            if (!cached || wantFull) {
                fullInfo = loadFull(key, stations, worlds);
                if (!cached) {
                    *view = static_cast<const JourneyView&>(*fullInfo);
                    if (!cache.empty() && stamp != 0 && view->error.empty()) writePreview(cache / fileName, stamp, *view);
                }
            }
            const std::lock_guard lock(m_mutex);
            if (generation != m_generation) continue;
            m_views.try_emplace(key, std::move(view));
            if (fullInfo && wantFull) m_fulls[key] = std::move(fullInfo);
        }
    }

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_thread;
    std::deque<std::string> m_viewQ;
    std::vector<std::string> m_fullQ;
    std::set<std::string> m_queuedViews, m_queuedFull;
    std::map<std::string, std::unique_ptr<JourneyView>> m_views;
    std::map<std::string, std::shared_ptr<JourneyFull>> m_fulls;
    std::vector<LauncherStation> m_stations, m_worlds;
    fs::path m_cache;
    std::string m_wanted;
    std::uint64_t m_generation = 0;
    bool m_stop = false;
};

NewJourney::NewJourney() : m_sil(std::make_unique<SilhouetteCache>()), m_loader(std::make_unique<JourneyLoader>()) { m_trains.emplace_back(); }
NewJourney::~NewJourney() = default;

void NewJourney::setVehiclesDir(std::filesystem::path dir) { m_sil->setDir(std::move(dir)); }
void NewJourney::setCacheDir(std::filesystem::path dir) { m_loader->setCacheDir(std::move(dir)); }

std::string NewJourney::key() const {
    const auto& items = list();
    if (items.empty()) return {};
    const std::string& stem = items[static_cast<std::size_t>(std::clamp(m_station, 0, static_cast<int>(items.size()) - 1))].stem;
    return m_mode == 1 ? "w:" + stem : stem;
}

const JourneyView* NewJourney::view() {
    const std::string k = key();
    return k.empty() ? nullptr : m_loader->view(k);
}

std::shared_ptr<const JourneyFull> NewJourney::full() {
    const std::string k = key();
    return k.empty() ? nullptr : m_loader->full(k);
}

void NewJourney::resetTrains() {
    for (Train& t : m_trains) t.placed = false;
    m_needSetup = true;
    m_needPlace = true;
}

void NewJourney::setStations(std::vector<LauncherStation> stations) {
    m_stations = std::move(stations);
    m_station = 0;
    m_viewFitted = false;
    m_loader->setSources(m_stations, m_worlds);
    for (const LauncherStation& s : m_stations) (void)m_loader->view(s.stem);
    resetTrains();
}

void NewJourney::setWorlds(std::vector<LauncherStation> worlds) {
    m_worlds = std::move(worlds);
    m_loader->setSources(m_stations, m_worlds);
    for (const LauncherStation& s : m_stations) (void)m_loader->view(s.stem);
    for (const LauncherStation& w : m_worlds) (void)m_loader->view("w:" + w.stem);
    resetTrains();
}

void NewJourney::refresh(std::vector<LauncherStation> stations, std::vector<LauncherStation> worlds) {
    const auto& items = list();
    const std::string stem = m_station >= 0 && m_station < static_cast<int>(items.size()) ? items[static_cast<std::size_t>(m_station)].stem : std::string();
    const int mode = m_mode;
    setStations(std::move(stations));
    setWorlds(std::move(worlds));
    m_mode = mode == 1 && m_worlds.empty() ? 0 : mode;
    m_step = 0;
    m_prevStep = 0;
    m_progress = 0.f;
    m_enter = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    if (!stem.empty()) select(stem);
    else if (!list().empty()) select(list().front().stem);
}

void NewJourney::setMode(int mode) {
    if (mode == m_mode || (mode == 1 && m_worlds.empty())) return;
    m_mode = mode;
    m_station = 0;
    if (!list().empty()) select(list().front().stem);
}

void NewJourney::gotoStep(int step) {
    step = std::clamp(step, 0, 2);
    if (step == m_step) return;
    m_prevStep = m_step;
    m_step = step;
    m_enter = ImGui::GetTime();
    m_viewFitted = false;
}

void NewJourney::select(const std::string& stem) {
    const auto& items = list();
    const auto it = std::find_if(items.begin(), items.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    if (it != items.end()) m_station = static_cast<int>(it - items.begin());
    m_error.clear();
    m_viewFitted = false;
    m_started = true;
    m_scrollToSel = true;
    resetTrains();
    if (!items.empty()) m_loader->want(key());
}

void NewJourney::settle() {
    if (list().empty() || !m_vehicles) return;
    const JourneyView* v = view();
    if (!v) return;
    if (m_needSetup) {
        for (Train& t : m_trains) {
            std::erase_if(t.cars, [&](const Car& c) {
                const auto d = m_vehicles->find(c.id);
                return d == m_vehicles->end() || std::abs(d->second.gauge - v->gauge) > 0.01;
            });
        }
        const bool any = std::any_of(m_trains.begin(), m_trains.end(), [](const Train& t) { return !t.cars.empty(); });
        if (!any) {
            std::string loco, wagon;
            for (const auto& [id, def] : *m_vehicles) {
                if (std::abs(def.gauge - v->gauge) > 0.01) continue;
                if (def.powered() && loco.empty()) loco = id;
                if (!def.powered() && wagon.empty()) wagon = id;
            }
            Train& t = m_trains.front();
            if (!loco.empty()) t.cars.push_back({loco, {}});
            if (!wagon.empty()) {
                for (int i = 0; i < 4; ++i) t.cars.push_back({wagon, {}});
            }
        }
        m_needSetup = false;
        m_needPlace = true;
    }
    if (m_needPlace) {
        if (const auto f = full()) {
            for (int i = 0; i < static_cast<int>(m_trains.size()); ++i) {
                if (!m_trains[static_cast<std::size_t>(i)].cars.empty() && !m_trains[static_cast<std::size_t>(i)].placed) autoPlace(i);
            }
            m_needPlace = false;
        }
    }
}

std::string NewJourney::vehicleLabel(const std::string& stem) const {
    if (!m_vehicles) return stem;
    const auto it = m_vehicles->find(stem);
    if (it == m_vehicles->end()) return stem;
    return it->second.label.empty() ? it->second.name : it->second.label;
}

bool NewJourney::hasLoco(const std::vector<Car>& cars) const {
    return m_vehicles && std::any_of(cars.begin(), cars.end(), [&](const Car& v) {
               const auto it = m_vehicles->find(v.id);
               return it != m_vehicles->end() && it->second.powered();
           });
}

bool NewJourney::layoutCars(const JourneyFull& st, const std::vector<Car>& cars, te::rail::TrackPosition front, std::vector<Span>* spans) const {
    if (!m_vehicles || cars.empty() || front.segment >= st.net.segments().size()) return false;
    if (std::abs(st.net.segment(front.segment).gauge - st.gauge) > 0.01) return false;
    te::rail::TrackPosition pos = front;
    double previous = 0.0;
    for (std::size_t i = 0; i < cars.size(); ++i) {
        const auto it = m_vehicles->find(cars[i].id);
        if (it == m_vehicles->end()) return false;
        const double len = it->second.length;
        if (i > 0) {
            const auto r = st.net.advance(pos, -(previous + len) * 0.5);
            if (r.blocked) return false;
            pos = r.position;
        }
        const auto f = st.net.advance(pos, len * 0.5);
        const auto b = st.net.advance(pos, -len * 0.5);
        if (f.blocked || b.blocked) return false;
        if (spans) spans->push_back({xz(st.net.worldPosition(f.position)), xz(st.net.worldPosition(b.position)), it->second.powered()});
        previous = len;
    }
    return true;
}

bool NewJourney::conflicts(const JourneyFull& st, const std::vector<Span>& spans, int except) const {
    for (int j = 0; j < static_cast<int>(m_trains.size()); ++j) {
        const Train& t = m_trains[static_cast<std::size_t>(j)];
        if (j == except || !t.placed || t.cars.empty()) continue;
        std::vector<Span> other;
        if (!layoutCars(st, t.cars, t.front, &other)) continue;
        for (const Span& a : spans) {
            for (const Span& b : other) {
                if (segmentDistance(a.a, a.b, b.a, b.b) < 2.0) return true;
            }
        }
    }
    return false;
}

bool NewJourney::placeable(const JourneyFull& st, const std::vector<Car>& cars, te::rail::TrackPosition front, int except, std::vector<Span>* spans) const {
    std::vector<Span> local;
    std::vector<Span>& out = spans ? *spans : local;
    if (!layoutCars(st, cars, front, &out)) return false;
    return !conflicts(st, out, except);
}

bool NewJourney::autoPlace(int index) {
    Train& train = m_trains[static_cast<std::size_t>(index)];
    train.placed = false;
    const auto fp = full();
    if (!fp || !fp->error.empty() || train.cars.empty()) return false;
    const JourneyFull& st = *fp;
    std::vector<te::rail::TrackPosition> candidates;
    if (st.start.segment < st.net.segments().size()) {
        candidates.push_back(st.start);
        te::rail::TrackPosition back = st.start;
        back.direction = static_cast<te::i8>(-back.direction);
        candidates.push_back(back);
    }
    std::vector<te::rail::SegmentId> order(st.net.segments().size());
    std::iota(order.begin(), order.end(), te::rail::SegmentId{0});
    std::sort(order.begin(), order.end(), [&](te::rail::SegmentId a, te::rail::SegmentId b) {
        return st.net.segment(a).curve.length() > st.net.segment(b).curve.length();
    });
    for (const te::rail::SegmentId id : order) {
        const double len = st.net.segment(id).curve.length();
        for (const double f : {0.5, 0.85, 0.15, 0.3, 0.7}) {
            for (const te::i8 dir : {te::i8{1}, te::i8{-1}}) candidates.push_back({id, len * f, dir});
        }
    }
    for (const te::rail::TrackPosition& c : candidates) {
        if (placeable(st, train.cars, c, index, nullptr)) {
            train.front = c;
            train.placed = true;
            return true;
        }
    }
    return false;
}

void NewJourney::consistChanged() {
    m_error.clear();
    Train& t = cur();
    const auto f = full();
    if (!f) {
        t.placed = false;
        m_needPlace = true;
        return;
    }
    if (t.placed && !t.cars.empty() && placeable(*f, t.cars, t.front, m_active, nullptr)) return;
    t.placed = false;
    if (!t.cars.empty()) autoPlace(m_active);
}

void NewJourney::addCar(const std::string& id) {
    const auto it = m_vehicles->find(id);
    if (it == m_vehicles->end()) return;
    std::vector<Car>& cars = cur().cars;
    if (it->second.powered() && !hasLoco(cars)) cars.insert(cars.begin(), {id, {}});
    else cars.push_back({id, {}});
    consistChanged();
}

void NewJourney::fitView() {
    const JourneyView* v = view();
    if (!v || v->lines.empty()) return;
    m_center = (v->lo + v->hi) * 0.5;
    const glm::dvec2 extent = glm::max(v->hi - v->lo, glm::dvec2(50.0));
    m_scale = std::min((m_mapSize.x - 80.0) / extent.x, (m_mapSize.y - 160.0) / extent.y);
    if (!(m_scale > 0.0)) m_scale = 1.0;
    m_center.y -= 40.0 / m_scale;
    m_viewFitted = true;
}

glm::vec2 NewJourney::toScreen(const glm::dvec2& p) const {
    const glm::dvec2 s = (p - m_center) * m_scale;
    return m_mapOrigin + m_mapSize * 0.5f + glm::vec2(s);
}

glm::dvec2 NewJourney::toWorld(const glm::vec2& p) const {
    return m_center + glm::dvec2(p - m_mapOrigin - m_mapSize * 0.5f) / m_scale;
}

std::string NewJourney::problem() {
    if (!m_error.empty()) return m_error;
    const JourneyView* v = view();
    if (!v) return "Wczytuję stację...";
    if (!v->error.empty()) return "Stacja się nie wczytała.";
    if (!full()) return "Wczytuję tory...";
    bool any = false;
    for (std::size_t i = 0; i < m_trains.size(); ++i) {
        const Train& t = m_trains[i];
        if (t.cars.empty()) continue;
        any = true;
        if (!t.placed) return m_trains.size() > 1 ? "Skład " + std::to_string(i + 1) + " nie mieści się na torach." : "Skład nie mieści się na torach. Skróć go.";
    }
    if (!any) return "Dodaj pojazdy.";
    if (!m_noPlayer && (m_trains.front().cars.empty() || !hasLoco(m_trains.front().cars))) return "Skład 1 potrzebuje lokomotywy (albo wybierz Bez gracza).";
    return {};
}

void NewJourney::startScenario() {
    const LauncherStation& s = list()[static_cast<std::size_t>(m_station)];
    m_scenario = {};
    if (m_mode == 1) m_scenario.world = s.stem;
    else m_scenario.station = s.stem;
    bool first = true;
    for (const Train& t : m_trains) {
        if (t.cars.empty() || !t.placed) continue;
        te::world::ScenarioConsist c;
        c.front = t.front;
        for (const Car& car : t.cars) {
            c.vehicles.push_back(car.id);
            std::string skin = car.skin;
            const auto sk = m_skins ? m_skins->find(car.id) : decltype(m_skins->end()){};
            if (!m_skins || sk == m_skins->end() || std::none_of(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == skin; })) skin.clear();
            c.skins.push_back(std::move(skin));
        }
        c.player = first && !m_noPlayer;
        c.handbrake = !c.player;
        m_scenario.consists.push_back(std::move(c));
        first = false;
    }
    m_scenario.noPlayer = m_noPlayer;
}

float NewJourney::drawTrainTabs(float x, float y, float maxWidth) {
    const float s = m_s;
    const int n = static_cast<int>(m_trains.size());
    const float add = 130.f * s;
    const float del = 38.f * s;
    const float tabW = std::clamp((maxWidth - add - del - 8.f * s * static_cast<float>(n + 1)) / static_cast<float>(n), 70.f * s, 130.f * s);
    float tx = x;
    int removeAt = -1;
    for (int i = 0; i < n; ++i) {
        ImGui::SetCursorScreenPos({tx, y});
        ImGui::PushID(i);
        const std::string label = "Skład " + std::to_string(i + 1);
        if (ui::tile(label.c_str(), tabW, 40.f * s, i == m_active)) {
            m_active = i;
            m_error.clear();
        }
        ImGui::PopID();
        tx += tabW + 8.f * s;
    }
    ImGui::SetCursorScreenPos({tx, y});
    if (n < 8 && ui::tile("+ Skład", add, 40.f * s)) {
        m_trains.emplace_back();
        m_active = static_cast<int>(m_trains.size()) - 1;
        m_error.clear();
    }
    tx += add + 8.f * s;
    if (n > 1) {
        ImGui::SetCursorScreenPos({tx, y + 4.f * s});
        if (ui::chip("##deltrain", "×", 32.f * s)) removeAt = m_active;
    }
    if (removeAt >= 0) {
        m_trains.erase(m_trains.begin() + removeAt);
        m_active = std::clamp(m_active, 0, static_cast<int>(m_trains.size()) - 1);
    }
    return 48.f * s;
}

void NewJourney::drawHeader(float w) {
    const float s = m_s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float h = 92.f * s;
    dl->AddRectFilled({0.f, 0.f}, {w, h}, ui::kNavy);
    dl->AddRectFilled({0.f, h - 4.f * s}, {w, h}, ui::kPoster);
    const float fill = w * (m_progress);
    dl->AddRectFilled({0.f, h - 4.f * s}, {fill, h}, ui::kSignWhite);
    text(dl, 40.f * s, {32.f * s, 18.f * s}, ui::kSignWhite, "Nowa jazda");
    const float box = 156.f * s;
    const float gap = 14.f * s;
    const float total = 3.f * box + 2.f * gap;
    float x = (w - total) * 0.5f;
    for (int i = 0; i < 3; ++i) {
        const bool active = i == m_step;
        const bool done = i < m_step;
        ImGui::SetCursorScreenPos({x, 20.f * s});
        ImGui::PushID(i);
        const bool clicked = ImGui::InvisibleButton("##step", {box, 48.f * s});
        const bool hot = ImGui::IsItemHovered();
        ImGui::PopID();
        const ImVec2 a{x, 20.f * s}, b{x + box, 68.f * s};
        dl->AddRectFilled(a, b, active ? ui::kPoster : hot && i < m_step ? kCardHot : IM_COL32(11, 30, 58, 255));
        dl->AddRect(a, b, active ? ui::kPoster : done ? ui::kSignWhite : IM_COL32(244, 244, 239, 70), 0.f, 2.f);
        const std::string label = std::to_string(i + 1) + "  " + kStepNames[i];
        const float fs = 26.f * s;
        const float tw = textWidth(fs, label.c_str());
        text(dl, fs, {x + (box - tw) * 0.5f, 20.f * s + (48.f * s - fs) * 0.5f - 2.f * s}, active ? ui::kNavy : done ? ui::kSignWhite : ui::kConcrete, label);
        if (clicked && i < m_step) gotoStep(i);
        x += box + gap;
    }
}

void NewJourney::drawFooter(float w, float h, JourneyAction& action) {
    const float s = m_s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float fh = 92.f * s;
    const float y = h - fh;
    dl->AddRectFilled({0.f, y}, {w, h}, ui::kNavy);
    dl->AddRectFilled({0.f, y}, {w, y + 2.f * s}, IM_COL32(244, 244, 239, 40));
    ImGui::SetCursorScreenPos({32.f * s, y + 24.f * s});
    if (ui::tile(m_step == 0 ? "Menu" : "Wstecz", 150.f * s, 44.f * s)) {
        if (m_step == 0) action = JourneyAction::Back;
        else gotoStep(m_step - 1);
    }
    ImGui::SetCursorScreenPos({32.f * s + 166.f * s, y + 34.f * s});
    if (ui::textLink("Zaawansowane")) action = JourneyAction::Advanced;

    const std::string prob = m_step >= 1 ? problem() : std::string{};
    const LauncherStation& st = list()[static_cast<std::size_t>(m_station)];
    double length = 0.0, mass = 0.0;
    std::size_t count = 0;
    int trains = 0;
    for (const Train& t : m_trains) {
        if (t.cars.empty()) continue;
        ++trains;
        for (const Car& c : t.cars) {
            ++count;
            if (const auto it = m_vehicles->find(c.id); it != m_vehicles->end()) {
                length += it->second.length;
                mass += it->second.mass / 1000.0;
            }
        }
    }
    std::string summary = st.name;
    if (m_step > 0) summary += "  ·  " + std::to_string(count) + " pojazdów" + (trains > 1 ? " w " + std::to_string(trains) + " składach" : "") + "  ·  " + decimal(length, 0) + " m  ·  " + decimal(mass, 0) + " t";
    const float bw = 280.f * s;
    const float textLeft = 32.f * s + 166.f * s + 170.f * s;
    const float textRight = w - bw - 64.f * s;
    const float avail = std::max(80.f, textRight - textLeft);
    const bool showProblem = !prob.empty() && m_step == 2;
    const std::string line = fitText(26.f * s, showProblem ? prob : summary, avail);
    text(dl, 26.f * s, {textLeft, y + (fh - 26.f * s) * 0.5f - 2.f * s}, showProblem ? ui::kSignal : ui::kSignWhite, line);

    const bool last = m_step == 2;
    const bool ready = !last || prob.empty();
    ImGui::SetCursorScreenPos({w - bw - 32.f * s, y + 14.f * s});
    const bool go = ui::bigButton(last ? "Jedź" : "Dalej", {bw, 64.f * s}, ready) || (ready && ImGui::IsKeyPressed(ImGuiKey_Enter, false) && !ImGui::GetIO().WantTextInput);
    if (go) {
        if (last) {
            startScenario();
            action = JourneyAction::Play;
        } else {
            gotoStep(m_step + 1);
        }
    }
}

void NewJourney::drawStepWhere(float x, float y, float w, float h) {
    const float s = m_s;
    const float listW = std::clamp(w * 0.34f, 340.f * s, 560.f * s);
    const float pad = 24.f * s;
    float cy = y + pad;
    if (!m_worlds.empty()) {
        const float half = (listW - pad - 8.f * s) * 0.5f;
        ImGui::SetCursorScreenPos({x + pad, cy});
        if (ui::tile("Stacje", half, 44.f * s, m_mode == 0)) setMode(0);
        ImGui::SetCursorScreenPos({x + pad + half + 8.f * s, cy});
        if (ui::tile("Światy", half, 44.f * s, m_mode == 1)) setMode(1);
        cy += 54.f * s;
    }
    ImGui::SetCursorScreenPos({x + pad, cy});
    ImGui::SetNextItemWidth(listW - pad);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(18, 48, 90, 255));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(244, 244, 239, 70));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12.f * s, 10.f * s});
    ImGui::InputTextWithHint("##search", "Szukaj...", m_search, sizeof(m_search));
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    cy += 52.f * s;

    std::vector<int> shown;
    const std::string needle = lowerCase(m_search);
    for (int i = 0; i < static_cast<int>(list().size()); ++i) {
        if (needle.empty() || lowerCase(list()[static_cast<std::size_t>(i)].name).find(needle) != std::string::npos) shown.push_back(i);
    }
    if (!ImGui::GetIO().WantTextInput && !shown.empty()) {
        const auto pos = std::find(shown.begin(), shown.end(), m_station);
        int idx = pos == shown.end() ? 0 : static_cast<int>(pos - shown.begin());
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) idx = std::min(idx + 1, static_cast<int>(shown.size()) - 1);
        else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) idx = std::max(idx - 1, 0);
        if (shown[static_cast<std::size_t>(idx)] != m_station) select(list()[static_cast<std::size_t>(shown[static_cast<std::size_t>(idx)])].stem);
    }

    const float cardH = 96.f * s;
    ImGui::SetCursorScreenPos({x + pad, cy});
    ImGui::BeginChild("##where_list", {listW - pad, y + h - cy - pad}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* cl = ImGui::GetWindowDrawList();
    int n = 0;
    for (const int i : shown) {
        const LauncherStation& entry = list()[static_cast<std::size_t>(i)];
        const JourneyView* si = m_loader->view(m_mode == 1 ? "w:" + entry.stem : entry.stem);
        const float t = ease(static_cast<float>(ImGui::GetTime() - m_enter) * 4.f - static_cast<float>(n) * 0.18f) * m_alpha;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float cw = ImGui::GetContentRegionAvail().x;
        ImGui::PushID(i);
        const bool clicked = ImGui::InvisibleButton("##card", {cw, cardH - 8.f * s});
        const bool hot = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool sel = i == m_station;
        if (sel && m_scrollToSel) {
            ImGui::SetScrollHereY(0.5f);
            m_scrollToSel = false;
        }
        const float slide = (1.f - t) * 30.f * s;
        const ImVec2 a{p.x + slide, p.y}, b{p.x + cw + slide, p.y + cardH - 8.f * s};
        cl->AddRectFilled(a, b, fade(sel ? kCardHot : hot ? kCard : IM_COL32(14, 38, 74, 255), t));
        if (sel) cl->AddRectFilled(a, {a.x + 6.f * s, b.y}, fade(ui::kPoster, t));
        cl->AddRect(a, b, fade(sel ? ui::kPoster : IM_COL32(244, 244, 239, 40), t), 0.f, sel ? 2.f : 1.f);
        const float thumbW = 120.f * s;
        if (si && si->error.empty()) {
            const glm::dvec2 extent = glm::max(si->hi - si->lo, glm::dvec2(30.0));
            const double sc = std::min((thumbW - 8.0) / extent.x, (cardH - 24.f * s) / extent.y);
            const glm::dvec2 mid = (si->lo + si->hi) * 0.5;
            const glm::vec2 c(a.x + 18.f * s + thumbW * 0.5f, (a.y + b.y) * 0.5f);
            const std::size_t stride = std::max<std::size_t>(1, si->lines.size() / 500);
            for (std::size_t li = 0; li < si->lines.size(); li += stride) {
                const auto& line = si->lines[li];
                if (line.size() < 2) continue;
                const glm::dvec2 pa = (line.front() - mid) * sc, pb = (line.back() - mid) * sc;
                cl->AddLine({c.x + static_cast<float>(pa.x), c.y + static_cast<float>(pa.y)}, {c.x + static_cast<float>(pb.x), c.y + static_cast<float>(pb.y)}, fade(sel ? ui::kPoster : kTrack, t), 1.3f);
            }
        }
        const float tx = a.x + 18.f * s + thumbW + 14.f * s;
        const float room = b.x - tx - 12.f * s;
        text(cl, 28.f * s, {tx, a.y + 14.f * s}, fade(ui::kSignWhite, t), fitText(28.f * s, entry.name, room));
        if (si && si->error.empty()) smallText(cl, {tx, a.y + 52.f * s}, fade(ui::kConcrete, t), decimal(si->trackKm, 1) + " km · " + std::to_string(si->switches) + " zwr.");
        else if (si) smallText(cl, {tx, a.y + 52.f * s}, fade(ui::kSignal, t), "nie wczytano");
        else smallText(cl, {tx, a.y + 52.f * s}, fade(ui::kConcrete, t), "wczytuję...");
        if (clicked && !sel) select(entry.stem);
        ImGui::SetCursorScreenPos({p.x, p.y + cardH});
        ++n;
    }
    if (shown.empty()) smallText(cl, ImGui::GetCursorScreenPos(), ui::kConcrete, "Nic nie pasuje.");
    ImGui::Dummy({1.f, 1.f});
    ImGui::EndChild();

    const float mx = x + listW + pad;
    drawMap(mx, y + pad, x + w - mx - pad, h - 2.f * pad, false);
}

void NewJourney::drawStepWith(float x, float y, float w, float h) {
    const float s = m_s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float pad = 32.f * s;
    const float avail = w - 2.f * pad;
    const std::vector<Car>& cars = cur().cars;
    double length = 0.0, mass = 0.0;
    for (const Car& c : cars) {
        if (const auto it = m_vehicles->find(c.id); it != m_vehicles->end()) {
            length += it->second.length;
            mass += it->second.mass / 1000.0;
        }
    }
    float cy = y + 22.f * s;
    text(dl, 30.f * s, {x + pad, cy}, ui::kPoster, "Skład");
    const float tabsX = x + pad + 120.f * s;
    const float used = drawTrainTabs(tabsX, cy - 6.f * s, avail - 120.f * s - 170.f * s);
    if (!cars.empty()) {
        ImGui::SetCursorScreenPos({x + pad + avail - 160.f * s, cy - 6.f * s});
        if (ui::tile("Wyczyść", 160.f * s, 40.f * s)) {
            cur().cars.clear();
            cur().placed = false;
            consistChanged();
        }
    }
    cy += used + 6.f * s;
    const std::string stats = cars.empty() ? "Pusty" : std::to_string(cars.size()) + " pojazdów  ·  " + decimal(length, 0) + " m  ·  " + decimal(mass, 0) + " t";
    smallText(dl, {x + pad, cy}, ui::kConcrete, stats + (m_active == 0 && !m_noPlayer ? "   ·   skład gracza" : "   ·   stoi"));
    cy += 30.f * s;

    const float stripH = 190.f * s;
    const int n = static_cast<int>(cars.size());
    const float gap = 8.f * s;
    const float tileW = n == 0 ? 190.f * s : std::clamp((avail - gap * static_cast<float>(n - 1)) / static_cast<float>(n), 96.f * s, 210.f * s);
    int removeAt = -1, moveFrom = -1, moveTo = -1;
    if (n == 0) {
        dl->AddRect({x + pad, cy}, {x + pad + avail, cy + stripH}, IM_COL32(244, 244, 239, 50), 0.f, 1.f);
        const std::string hint = "Dodaj pojazdy z biblioteki poniżej";
        text(dl, 26.f * s, {x + pad + (avail - textWidth(26.f * s, hint.c_str())) * 0.5f, cy + stripH * 0.5f - 14.f * s}, ui::kConcrete, hint);
    }
    for (int i = 0; i < n; ++i) {
        Car& car = cur().cars[static_cast<std::size_t>(i)];
        const auto def = m_vehicles->find(car.id);
        const bool powered = def != m_vehicles->end() && def->second.powered();
        const float t = ease(static_cast<float>(ImGui::GetTime() - m_enter) * 4.f - static_cast<float>(i) * 0.1f) * m_alpha;
        const float tx = x + pad + static_cast<float>(i) * (tileW + gap);
        const ImVec2 a{tx, cy + (1.f - t) * 20.f * s}, b{tx + tileW, a.y + stripH};
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##car", {tileW, stripH}, ImGuiButtonFlags_MouseButtonLeft);
        const bool hot = ImGui::IsMouseHoveringRect(a, b) && !ImGui::IsPopupOpen("##skinpick");
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
            ImGui::SetDragDropPayload("CAR", &i, sizeof(int));
            ImGui::TextUnformatted(vehicleLabel(car.id).c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("CAR")) {
                moveFrom = *static_cast<const int*>(pl->Data);
                moveTo = i;
            }
            ImGui::EndDragDropTarget();
        }
        const bool tileHot = hot || ImGui::IsItemActive();
        dl->AddRectFilled(a, b, fade(tileHot ? kCardHot : kCard, t));
        dl->AddRect(a, b, fade(powered ? ui::kPoster : IM_COL32(244, 244, 239, 60), t), 0.f, powered ? 2.f : 1.f);
        drawSilhouette(dl, m_sil->get(car.id), {a.x + 6.f * s, a.y + 10.f * s}, tileW - 12.f * s, 90.f * s, powered ? ui::kPoster : kWagon, t, true);
        const float lw = tileW - 16.f * s;
        text(dl, 24.f * s, {a.x + 10.f * s, a.y + 108.f * s}, fade(ui::kSignWhite, t), fitText(24.f * s, vehicleLabel(car.id), lw));
        const auto sk = m_skins ? m_skins->find(car.id) : decltype(m_skins->end()){};
        const bool hasSkins = m_skins && sk != m_skins->end() && sk->second.size() > 1;
        if (hasSkins) {
            const auto curSkin = std::find_if(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == car.skin; });
            const te::assets::SkinEntry& shown = curSkin == sk->second.end() ? sk->second.front() : *curSkin;
            const std::string label = shown.number.empty() ? shown.stem : shown.number;
            ImGui::SetCursorScreenPos({a.x + 8.f * s, a.y + 140.f * s});
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(11, 30, 58, 255));
            if (ImGui::Button((fitText(19.f, label, tileW - 50.f * s) + "  v").c_str(), {tileW - 16.f * s, std::max(30.f * s, 28.f)})) {
                m_skinCar = i;
                m_openSkin = true;
            }
            ImGui::PopStyleColor();
        } else {
            smallText(dl, {a.x + 10.f * s, a.y + 146.f * s}, fade(ui::kConcrete, t), decimal(def != m_vehicles->end() ? def->second.length : 0.0, 1) + " m");
        }
        if (hot) {
            ImGui::SetCursorScreenPos({b.x - 34.f * s, a.y + 4.f * s});
            if (ui::chip("##del", "×", 30.f * s)) removeAt = i;
        }
        ImGui::PopID();
    }
    if (moveFrom >= 0 && moveTo >= 0 && moveFrom != moveTo) {
        std::vector<Car>& cc = cur().cars;
        Car moved = cc[static_cast<std::size_t>(moveFrom)];
        cc.erase(cc.begin() + moveFrom);
        cc.insert(cc.begin() + moveTo, std::move(moved));
        consistChanged();
    }
    if (removeAt >= 0) {
        cur().cars.erase(cur().cars.begin() + removeAt);
        consistChanged();
    }
    if (m_openSkin) {
        ImGui::OpenPopup("##skinpick");
        m_openSkin = false;
    }
    if (ImGui::BeginPopup("##skinpick")) {
        if (m_skinCar >= 0 && m_skinCar < static_cast<int>(cur().cars.size()) && m_skins) {
            Car& car = cur().cars[static_cast<std::size_t>(m_skinCar)];
            const auto sk = m_skins->find(car.id);
            if (sk != m_skins->end()) {
                for (const te::assets::SkinEntry& e : sk->second) {
                    const std::string label = e.number.empty() ? e.stem : e.number + "   " + e.stem;
                    if (ImGui::Selectable(label.c_str(), e.stem == car.skin || (car.skin.empty() && &e == &sk->second.front()))) car.skin = e.stem;
                }
            }
        }
        ImGui::EndPopup();
    }
    cy += stripH + 22.f * s;

    text(dl, 30.f * s, {x + pad, cy}, ui::kPoster, "Biblioteka");
    const char* filters[3] = {"Wszystkie", "Lokomotywy", "Wagony"};
    float fx = x + pad + 210.f * s;
    for (int i = 0; i < 3; ++i) {
        ImGui::SetCursorScreenPos({fx, cy - 4.f * s});
        if (ui::tile(filters[i], 172.f * s, 40.f * s, m_filter == i)) m_filter = i;
        fx += 180.f * s;
    }
    cy += 52.f * s;

    const JourneyView* v = view();
    const float cardW = 240.f * s, cardH = 150.f * s;
    const int cols = std::max(1, static_cast<int>((avail + gap) / (cardW + gap)));
    ImGui::SetCursorScreenPos({x + pad, cy});
    ImGui::BeginChild("##library", {avail, y + h - cy - 16.f * s}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* cl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    int k = 0;
    if (!v) smallText(cl, origin, ui::kConcrete, "Wczytuję stację...");
    for (const auto& [id, def] : *m_vehicles) {
        if (!v || std::abs(def.gauge - v->gauge) > 0.01) continue;
        if (m_filter == 1 && !def.powered()) continue;
        if (m_filter == 2 && def.powered()) continue;
        const int col = k % cols, row = k / cols;
        const float t = ease(static_cast<float>(ImGui::GetTime() - m_enter) * 4.f - static_cast<float>(k) * 0.05f) * m_alpha;
        const ImVec2 a{origin.x + static_cast<float>(col) * (cardW + gap), origin.y + static_cast<float>(row) * (cardH + gap) + (1.f - t) * 16.f * s};
        const ImVec2 b{a.x + cardW, a.y + cardH};
        ImGui::SetCursorScreenPos({a.x, origin.y + static_cast<float>(row) * (cardH + gap)});
        ImGui::PushID(id.c_str());
        const bool clicked = ImGui::InvisibleButton("##add", {cardW, cardH});
        const bool hot = ImGui::IsItemHovered();
        ImGui::PopID();
        cl->AddRectFilled(a, b, fade(hot ? kCardHot : kCard, t));
        cl->AddRect(a, b, fade(hot ? ui::kPoster : IM_COL32(244, 244, 239, 50), t), 0.f, hot ? 2.f : 1.f);
        drawSilhouette(cl, m_sil->get(id), {a.x + 8.f * s, a.y + 10.f * s}, cardW - 16.f * s, 74.f * s, def.powered() ? ui::kPoster : kWagon, t, true);
        text(cl, 24.f * s, {a.x + 12.f * s, a.y + 92.f * s}, fade(ui::kSignWhite, t), fitText(24.f * s, vehicleLabel(id), cardW - 24.f * s));
        smallText(cl, {a.x + 12.f * s, a.y + 122.f * s}, fade(ui::kConcrete, t), std::string(def.powered() ? "lokomotywa" : "wagon") + " · " + decimal(def.length, 1) + " m");
        if (hot) cl->AddRectFilled({b.x - 40.f * s, a.y}, {b.x, a.y + 40.f * s}, ui::kPoster);
        if (hot) text(cl, 34.f * s, {b.x - 31.f * s, a.y + 1.f * s}, ui::kNavy, "+");
        if (clicked) addCar(id);
        ++k;
    }
    ImGui::SetCursorScreenPos({origin.x, origin.y + static_cast<float>((k + cols - 1) / cols) * (cardH + gap)});
    ImGui::Dummy({0.f, 4.f});
    ImGui::EndChild();
}

void NewJourney::drawStepHow(float x, float y, float w, float h) {
    const float s = m_s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float panelW = std::clamp(w * 0.3f, 360.f * s, 520.f * s);
    const float pad = 28.f * s;
    drawMap(x + pad, y + pad, w - panelW - 3.f * pad, h - 2.f * pad, true);

    const float cx = x + w - panelW - pad;
    float cy = y + pad;
    const float inner = panelW;
    const LauncherStation& st = list()[static_cast<std::size_t>(m_station)];
    dl->AddRectFilled({cx, cy}, {cx + inner, cy + 80.f * s}, ui::kNavy);
    dl->AddRect({cx + 5.f * s, cy + 5.f * s}, {cx + inner - 5.f * s, cy + 75.f * s}, ui::kSignWhite, 0.f, 2.f);
    text(dl, 32.f * s, {cx + 22.f * s, cy + 20.f * s}, ui::kSignWhite, fitText(32.f * s, st.name, inner - 44.f * s));
    cy += 100.f * s;

    text(dl, 28.f * s, {cx, cy}, ui::kPoster, "Start");
    cy += 42.f * s;
    const float half = (inner - 10.f * s) * 0.5f;
    ImGui::SetCursorScreenPos({cx, cy});
    ImGui::BeginDisabled(m_noPlayer);
    if (ui::tile("W kabinie", half, 60.f * s, m_cab && !m_noPlayer)) m_cab = true;
    ImGui::SetCursorScreenPos({cx + half + 10.f * s, cy});
    if (ui::tile("Z zewnątrz", half, 60.f * s, !m_cab && !m_noPlayer)) m_cab = false;
    ImGui::EndDisabled();
    cy += 70.f * s;
    ImGui::SetCursorScreenPos({cx, cy});
    if (ui::tile("Bez gracza: składy stoją, wolna kamera", inner, 52.f * s, m_noPlayer)) m_noPlayer = !m_noPlayer;
    cy += 70.f * s;

    text(dl, 28.f * s, {cx, cy}, ui::kPoster, "Składy");
    cy += 40.f * s;
    cy += drawTrainTabs(cx, cy, inner);
    cy += 8.f * s;
    ImGui::SetCursorScreenPos({cx, cy});
    if (ui::tile("Ustaw automatycznie", inner, 48.f * s)) {
        m_error.clear();
        if (!autoPlace(m_active)) m_error = "Nie ma miejsca na ten skład.";
        m_viewFitted = false;
    }
    cy += 56.f * s;
    ImGui::SetCursorScreenPos({cx, cy});
    if (ui::tile("Obróć  (R)", inner, 48.f * s)) m_flipRequest = true;
    cy += 62.f * s;
    smallText(dl, {cx, cy}, ui::kConcrete, "Kliknij tor, aby postawić wybrany skład.");
    cy += 26.f * s;
    smallText(dl, {cx, cy}, ui::kConcrete, "Prawy przycisk przesuwa mapę, kółko zbliża.");
    (void)h;
}

void NewJourney::drawMap(float x, float y, float w, float h, bool interactive) {
    const JourneyView* v = view();
    const float s = m_s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    m_mapOrigin = {x, y};
    m_mapSize = {w, h};
    dl->AddRectFilled({x, y}, {x + w, y + h}, fade(kMapBg, m_alpha));
    dl->AddRect({x, y}, {x + w, y + h}, fade(IM_COL32(244, 244, 239, 50), m_alpha), 0.f, 1.f);
    if (!v) {
        text(dl, 26.f * s, {x + 24.f * s, y + 24.f * s}, ui::kConcrete, "Wczytuję...");
        return;
    }
    if (!v->error.empty()) {
        text(dl, 26.f * s, {x + 24.f * s, y + 24.f * s}, ui::kSignal, fitText(26.f * s, v->error, w - 48.f * s));
        return;
    }
    const std::shared_ptr<const JourneyFull> f = interactive ? full() : nullptr;
    if (!m_viewFitted) {
        fitView();
        std::vector<Span> spans;
        if (f && cur().placed && layoutCars(*f, cur().cars, cur().front, &spans) && !spans.empty()) {
            const glm::dvec2 a = spans.front().a, b = spans.back().b;
            m_center = (a + b) * 0.5;
            const double reach = std::max(glm::length(a - b) * 3.0, 450.0);
            m_scale = std::max(m_scale, std::min(static_cast<double>(w), static_cast<double>(h)) / reach);
        }
    }
    ImGui::SetCursorScreenPos({x, y});
    ImGui::InvisibleButton("##canvas", {w, h}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    ImGuiIO& io = ImGui::GetIO();
    if (hovered && io.MouseWheel != 0.f) {
        const glm::vec2 mouse{io.MousePos.x, io.MousePos.y};
        const glm::dvec2 before = toWorld(mouse);
        m_scale = std::clamp(m_scale * std::pow(1.2, io.MouseWheel), 0.02, 40.0);
        m_center += before - toWorld(mouse);
    }
    if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) m_center -= glm::dvec2(io.MouseDelta.x, io.MouseDelta.y) / m_scale;
    dl->PushClipRect({x, y}, {x + w, y + h}, true);
    for (const te::world::PlatformPiece& p : v->platforms) {
        if (v->platforms.size() > 4000 && m_scale < 0.05) break;
        const glm::dvec2 a{p.x0, p.z0}, b{p.x1, p.z1};
        const double len = glm::length(b - a);
        if (len < 1e-6) continue;
        const glm::dvec2 n = glm::dvec2(-(b - a).y, (b - a).x) / len * (p.width * 0.5);
        const glm::vec2 q[4] = {toScreen(a + n), toScreen(b + n), toScreen(b - n), toScreen(a - n)};
        dl->AddQuadFilled({q[0].x, q[0].y}, {q[1].x, q[1].y}, {q[2].x, q[2].y}, {q[3].x, q[3].y}, fade(kPlatform, m_alpha));
    }
    const float lineWidth = std::clamp(static_cast<float>(m_scale) * 1.4f, 1.2f, 3.f);
    for (const auto& line : v->lines) {
        if (line.size() < 2) continue;
        glm::vec2 last = toScreen(line.front());
        for (std::size_t i = 1; i < line.size(); ++i) {
            const glm::vec2 b = toScreen(line[i]);
            const bool end = i + 1 == line.size();
            const glm::vec2 d = b - last;
            if (!end && d.x * d.x + d.y * d.y < 4.f) continue;
            const bool outside = (last.x < x && b.x < x) || (last.x > x + w && b.x > x + w) || (last.y < y && b.y < y) || (last.y > y + h && b.y > y + h);
            if (!outside) dl->AddLine({last.x, last.y}, {b.x, b.y}, fade(kTrack, m_alpha), lineWidth);
            last = b;
        }
    }
    if (interactive && f) {
        const JourneyFull& st = *f;
        const float trainWidth = std::clamp(static_cast<float>(m_scale) * 3.2f, 5.f, 14.f);
        auto drawTrain = [&](const std::vector<Span>& spans, ImU32 body, ImU32 head) {
            for (const Span& sp : spans) {
                const glm::vec2 a = toScreen(sp.a), b = toScreen(sp.b);
                const glm::vec2 d = glm::length(b - a) > 3.f ? glm::normalize(b - a) * 1.f : glm::vec2(0.f);
                dl->AddLine({a.x + d.x, a.y + d.y}, {b.x - d.x, b.y - d.y}, sp.powered ? head : body, trainWidth);
            }
            if (!spans.empty()) frontArrow(dl, toScreen(spans.front().a), toScreen(spans.front().b), head);
        };
        for (int j = 0; j < static_cast<int>(m_trains.size()); ++j) {
            const Train& t = m_trains[static_cast<std::size_t>(j)];
            if (j == m_active || !t.placed || t.cars.empty()) continue;
            std::vector<Span> spans;
            if (layoutCars(st, t.cars, t.front, &spans)) {
                drawTrain(spans, IM_COL32(120, 150, 190, 255), IM_COL32(150, 190, 235, 255));
                if (!spans.empty()) {
                    const glm::vec2 lp = toScreen(spans.front().a);
                    text(dl, 20.f * s, {lp.x + 8.f, lp.y - 26.f * s}, ui::kSignWhite, std::to_string(j + 1));
                }
            }
        }
        if (cur().placed) {
            std::vector<Span> spans;
            if (layoutCars(st, cur().cars, cur().front, &spans)) {
                drawTrain(spans, kWagon, ui::kPoster);
                if (!spans.empty() && m_trains.size() > 1) {
                    const glm::vec2 lp = toScreen(spans.front().a);
                    text(dl, 20.f * s, {lp.x + 8.f, lp.y - 26.f * s}, ui::kPoster, std::to_string(m_active + 1));
                }
            }
        }
        bool hoverValid = false;
        bool hoverTrack = false;
        te::rail::TrackPosition hover{};
        if (hovered && !cur().cars.empty()) {
            const glm::dvec2 wp = toWorld({io.MousePos.x, io.MousePos.y});
            if (const auto near = st.net.nearest({wp.x, 0.0, wp.y}, 14.0 / m_scale)) {
                hoverTrack = true;
                hover = {near->segment, near->s, cur().placed ? cur().front.direction : te::i8{1}};
                std::vector<Span> spans;
                hoverValid = placeable(st, cur().cars, hover, m_active, &spans);
                const glm::vec2 p = toScreen(xz(st.net.worldPosition(hover)));
                dl->AddCircle({p.x, p.y}, 7.f, hoverValid ? ui::kPoster : ui::kSignal, 0, 2.f);
                if (hoverValid) drawTrain(spans, kPreview, kPreview);
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            if (hoverValid) {
                cur().front = hover;
                cur().placed = true;
                m_error.clear();
            } else if (hoverTrack) {
                m_error = "Tu skład się nie zmieści.";
            }
        }
        if (m_flipRequest || ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            m_flipRequest = false;
            if (cur().placed) {
                te::rail::TrackPosition flipped = cur().front;
                flipped.direction = static_cast<te::i8>(-flipped.direction);
                if (placeable(st, cur().cars, flipped, m_active, nullptr)) cur().front = flipped;
                else m_error = "Po obróceniu skład się nie zmieści.";
            }
        }
    } else if (interactive) {
        text(dl, 26.f * s, {x + 24.f * s, y + 24.f * s}, ui::kConcrete, "Wczytuję tory...");
    }
    dl->PopClipRect();
    ImGui::SetCursorScreenPos({x + 20.f * s, y + h - 62.f * s});
    if (ui::tile(m_mode == 1 ? "Cały świat" : "Cała stacja", 170.f * s, 42.f * s)) fitView();
    if (!interactive) {
        const std::string title = list()[static_cast<std::size_t>(m_station)].name;
        text(dl, 38.f * s, {x + 22.f * s, y + 16.f * s}, ui::kSignWhite, fitText(38.f * s, title, w - 44.f * s));
        std::string stats;
        auto add = [&](const std::string& part) { stats += (stats.empty() ? "" : "   ·   ") + part; };
        add(decimal(v->trackKm, 1) + " km torów");
        add(std::to_string(v->switches) + " zwrotnic");
        add(std::to_string(static_cast<int>(std::lround(v->platformM))) + " m peronów");
        if (v->tiles > 0) add(std::to_string(v->tiles) + " kafli");
        smallText(dl, {x + 24.f * s, y + 64.f * s}, ui::kConcrete, stats);
        if (!v->exits.empty()) smallText(dl, {x + 24.f * s, y + 88.f * s}, ui::kConcrete, "Wyjazdy: " + v->exits);
    }
}

JourneyAction NewJourney::draw() {
    JourneyAction action = JourneyAction::None;
    if (m_stations.empty() || !m_vehicles) return JourneyAction::Back;
    m_station = std::clamp(m_station, 0, static_cast<int>(list().size()) - 1);
    if (!m_started) {
        m_enter = ImGui::GetTime();
        select(list()[static_cast<std::size_t>(m_station)].stem);
    }
    settle();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    m_s = std::clamp(std::min(screen.x / 1920.f, screen.y / 1080.f), 0.75f, 2.5f);
    const float s = m_s;
    const float dt = ImGui::GetIO().DeltaTime;
    const float target = static_cast<float>(m_step + 1) / 3.f;
    m_progress += (target - m_progress) * std::min(1.f, dt * 8.f);
    const float enterT = ease(static_cast<float>(ImGui::GetTime() - m_enter) * 4.f);
    m_alpha = enterT;

    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(screen);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                        ImGuiWindowFlags_NoScrollWithMouse;
    if (ImGui::Begin("##journey", nullptr, kFlags)) {
        const float top = 92.f * s, foot = 92.f * s;
        const float slide = (1.f - enterT) * 60.f * s * (m_step >= m_prevStep ? 1.f : -1.f);
        const float cy = top;
        const float ch = screen.y - top - foot;
        ImGui::PushClipRect({0.f, top}, {screen.x, screen.y - foot}, true);
        switch (m_step) {
        case 0: drawStepWhere(slide, cy, screen.x, ch); break;
        case 1: drawStepWith(slide, cy, screen.x, ch); break;
        default: drawStepHow(slide, cy, screen.x, ch); break;
        }
        ImGui::PopClipRect();
        drawHeader(screen.x);
        drawFooter(screen.x, screen.y, action);
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    if (action == JourneyAction::None && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsPopupOpen("##skinpick") && !ImGui::GetIO().WantTextInput) {
        if (m_step == 0) action = JourneyAction::Back;
        else gotoStep(m_step - 1);
    }
    return action;
}

} // namespace game
