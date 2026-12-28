#include "generator_panel.hpp"

#include <cfloat>

#include "ui_theme.hpp"

#include <curl/curl.h>

#include "te/core/log.hpp"
#include "te/osm/nmt.hpp"
#include "te/osm/pbf.hpp"
#include "te/osm/station_generator.hpp"
#include "te/osm/station_merge.hpp"
#include "te/world/station_file.hpp"
#include "te/world/mods.hpp"

#include <imgui.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <functional>
#include <set>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <thread>
#include <tuple>
#include <unordered_map>

namespace game {
namespace {

constexpr double kPi = 3.14159265358979323846;

std::optional<std::string> readFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool writeFile(const std::filesystem::path& p, std::string_view text) {
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary);
    out << text;
    return static_cast<bool>(out);
}

// Terrain heights of the station area from GUGiK's NMT (WCS, only the requested box, cached next to the OSM data).
te::world::Terrain loadTerrain(const std::filesystem::path& osmDir, const std::string& stem, const std::vector<std::pair<double, double>>& ring,
                               double lat0, double lon0, bool allowDownload, std::atomic<float>& progress, std::string& note) {
    te::osm::GeoBox box{1e9, 1e9, -1e9, -1e9};
    for (const auto& [lon, lat] : ring) {
        box.south = std::min(box.south, lat);
        box.north = std::max(box.north, lat);
        box.west = std::min(box.west, lon);
        box.east = std::max(box.east, lon);
    }
    const te::osm::NmtRequest req = te::osm::nmtRequest(box);
    const auto tif = osmDir / (stem + ".nmt.tif");
    const auto key = osmDir / (stem + ".nmt.txt");
    std::string bytes;
    const auto cachedKey = readFile(key);
    if (cachedKey && *cachedKey == req.url) {
        if (auto c = readFile(tif)) bytes = std::move(*c);
    }
    if (bytes.empty() && !allowDownload) {
        note = "bez wysokości terenu (pobieranie NMT wyłączone, zaznacz pole przy Generuj)";
        return {};
    }
    if (bytes.empty()) {
        static const bool curlReady = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
        (void)curlReady;
        constexpr std::size_t kMaxBytes = 8u << 20;
        CURL* curl = curl_easy_init();
        if (!curl) return {};
        curl_easy_setopt(curl, CURLOPT_URL, req.url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "785editor/0.1 (railway simulator station editor)");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 180L);
        curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT));
        struct Sink {
            std::string* out;
            std::size_t max;
        } sink{&bytes, kMaxBytes};
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, +[](char* data, size_t size, size_t count, void* user) -> size_t {
            auto* s = static_cast<Sink*>(user);
            if (s->out->size() + size * count > s->max) return 0;
            s->out->append(data, size * count);
            return size * count;
        });
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
        struct Prog {
            std::atomic<float>* out;
            double expected;
        } prog{&progress, std::max(1.0, static_cast<double>(req.width) * req.height * 4.0)};
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &prog);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, +[](void* user, curl_off_t, curl_off_t now, curl_off_t, curl_off_t) -> int {
            auto* pr = static_cast<Prog*>(user);
            pr->out->store(0.04f + 0.30f * static_cast<float>(std::min(1.0, static_cast<double>(now) / pr->expected)));
            return 0;
        });
        const CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_easy_cleanup(curl);
        if (rc != CURLE_OK || status != 200) {
            note = std::format("wysokości NMT: brak odpowiedzi ({})", rc != CURLE_OK ? curl_easy_strerror(rc) : std::format("status {}", status));
            return {};
        }
    }
    const auto raster = te::osm::parseNmtTiff({reinterpret_cast<const te::u8*>(bytes.data()), bytes.size()}, req);
    if (!raster) {
        note = "wysokości NMT: " + raster.error().message;
        return {};
    }
    if (!cachedKey || *cachedKey != req.url) {
        writeFile(tif, bytes);
        writeFile(key, req.url);
    }
    const double kx = 111320.0 * std::cos(lat0 * kPi / 180.0), kz = 110540.0;
    double x0 = 1e18, z0 = 1e18, x1 = -1e18, z1 = -1e18;
    for (const auto& [lon, lat] : ring) {
        const double x = (lon - lon0) * kx, z = -(lat - lat0) * kz;
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        z0 = std::min(z0, z);
        z1 = std::max(z1, z);
    }
    auto terrain = te::osm::buildTerrain(raster.value(), lat0, lon0, x0 - 150.0, z0 - 150.0, x1 + 150.0, z1 + 150.0);
    if (!terrain) {
        note = "wysokości NMT: " + terrain.error().message;
        return {};
    }
    return std::move(terrain.value());
}

unsigned colorOf(const te::osm::Element& w, float& width, bool& closed) {
    closed = w.nodes.size() >= 4 && w.nodes.front() == w.nodes.back();
    width = 1.f;
    if (w.tag("railway") == "rail") {
        width = 2.f;
        return IM_COL32(40, 40, 40, 255);
    }
    if (w.tag("railway") == "platform" || w.tag("public_transport") == "platform") return IM_COL32(150, 120, 90, 255);
    if (!w.tag("building").empty()) return IM_COL32(190, 150, 140, 255);
    if (!w.tag("highway").empty()) {
        closed = false;
        const auto hw = w.tag("highway");
        width = (hw == "footway" || hw == "path" || hw == "cycleway" || hw == "service" || hw == "track") ? 1.f : 2.f;
        return IM_COL32(250, 250, 250, 255);
    }
    if (w.tag("landuse") == "forest" || w.tag("natural") == "wood") return IM_COL32(110, 160, 100, 255);
    if (w.tag("natural") == "water") return IM_COL32(110, 150, 210, 255);
    if (!w.tag("barrier").empty()) return IM_COL32(120, 100, 80, 160);
    return 0;
}

std::string pickPbf() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetForegroundWindow();
    ofn.lpstrFilter = L"Dane OSM (*.osm.pbf)\0*.pbf\0";
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return std::filesystem::path(buffer).string();
#endif
    return {};
}

// Element objects of an OSM API / Overpass JSON body appended to `out`, once per type+id.
void appendElements(const std::string& body, std::vector<std::string>& out, std::set<std::string>& seen) {
    const std::size_t key = body.find("\"elements\"");
    if (key == std::string::npos) return;
    std::size_t i = body.find('[', key);
    if (i == std::string::npos) return;
    for (++i; i < body.size(); ++i) {
        if (body[i] == ']') break;
        if (body[i] != '{') continue;
        int depth = 0;
        bool inString = false;
        std::size_t j = i;
        for (; j < body.size(); ++j) {
            const char c = body[j];
            if (inString) {
                if (c == '\\') ++j;
                else if (c == '"') inString = false;
            } else if (c == '"') {
                inString = true;
            } else if (c == '{') {
                ++depth;
            } else if (c == '}' && --depth == 0) {
                break;
            }
        }
        if (j >= body.size()) break;
        std::string obj = body.substr(i, j - i + 1);
        const std::size_t t = obj.find("\"type\":\"");
        const std::size_t d = obj.find("\"id\":");
        if (t != std::string::npos && d != std::string::npos) {
            const std::size_t e = obj.find('"', t + 8);
            const std::size_t end = obj.find_first_of(",}", d + 5);
            const std::string id = obj.substr(t + 8, e - t - 8) + obj.substr(d + 5, end - d - 5);
            if (seen.insert(id).second) out.push_back(std::move(obj));
        }
        i = j;
    }
}

} // namespace

void GeneratorPanel::setAssetsDir(std::filesystem::path assets) {
    m_assets = std::move(assets);
    loadSource();
    scanData();
}

void GeneratorPanel::loadSource() {
    const auto text = readFile(m_assets / "osm" / "source.txt");
    if (!text) return;
    const auto nl = text->find('\n');
    m_pbfPath = nl == std::string::npos ? std::string() : text->substr(nl + 1);
    while (!m_pbfPath.empty() && (m_pbfPath.back() == '\n' || m_pbfPath.back() == '\r')) m_pbfPath.pop_back();
    m_source = (!m_pbfPath.empty() && text->front() == 'f') ? 0 : 1;
}

void GeneratorPanel::saveSource() const {
    writeFile(m_assets / "osm" / "source.txt", std::string(m_source == 0 ? "file\n" : "internet\n") + m_pbfPath);
}

void GeneratorPanel::startPbfRead() {
    if (m_fetchState == 1) return;
    if (m_fetch.joinable()) m_fetch.join();
    const auto boxes = te::osm::osmBoxes(ringLonLat());
    m_fetchPath = m_assets / "osm" / (te::osm::slugName(stationName()) + ".json");
    m_fetchBytes = 0;
    m_fetchProgress = 0.f;
    m_fetchState = 1;
    m_fetch = std::thread([this, boxes, pbf = std::filesystem::path(m_pbfPath), path = m_fetchPath] {
        auto r = te::osm::readPbf(pbf, boxes, [this](float v) { m_fetchProgress = v; });
        std::string error;
        bool ok = false;
        if (!r) {
            error = r.error().message;
        } else if (r.value().elements.empty()) {
            error = "w pliku nie ma danych dla tego obszaru";
        } else {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
            ok = writeFile(path, te::osm::formatOverpassJson(r.value()));
            if (!ok) error = "nie da się zapisać " + path.string();
        }
        {
            std::lock_guard lock(m_fetchMutex);
            m_fetchError = error;
        }
        m_fetchState = ok ? 2 : 3;
    });
}

void GeneratorPanel::scanData() {
    m_dataFiles.clear();
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(m_assets / "osm", ec)) {
        const std::string n = e.path().filename().string();
        const bool data = n.ends_with(".json.gz") || n.ends_with(".json");
        if (data && n.find("_barriers.") == std::string::npos) m_dataFiles.push_back(e.path());
    }
    std::sort(m_dataFiles.begin(), m_dataFiles.end());
}

glm::dvec2 GeneratorPanel::toLocal(double lat, double lon) const {
    return {(lon - m_lon0) * m_kx, -(lat - m_lat0) * 110540.0};
}

std::pair<double, double> GeneratorPanel::toLonLat(glm::dvec2 p) const {
    return {m_lon0 + p.x / m_kx, m_lat0 - p.y / 110540.0};
}

void GeneratorPanel::loadData(te::usize index) {
    if (m_previewJob.valid()) m_previewJob.wait();
    m_exits.clear();
    const auto& path = m_dataFiles[index];
    std::string stem = path.filename().string();
    stem = stem.substr(0, stem.find('.'));
    std::vector<std::filesystem::path> files{path};
    for (const char* ext : {"_barriers.json.gz", "_barriers.json"}) {
        if (std::filesystem::exists(path.parent_path() / (stem + ext))) files.push_back(path.parent_path() / (stem + ext));
    }
    auto data = te::osm::loadOsmFiles(files);
    if (!data) {
        m_message = data.error().message;
        return;
    }
    m_data = std::move(data).value();
    m_loadedStem = stem;
    double s = 90, n = -90, w = 180, e = -180;
    std::unordered_map<te::i64, const te::osm::Element*> nodes;
    for (const auto& el : m_data.elements) {
        if (el.type != te::osm::ElementType::Node || !el.hasPos) continue;
        nodes[el.id] = &el;
    }
    for (const auto& el : m_data.elements) {
        if (el.type != te::osm::ElementType::Way) continue;
        for (const te::i64 id : el.nodes) {
            const auto it = nodes.find(id);
            if (it == nodes.end()) continue;
            s = std::min(s, it->second->lat);
            n = std::max(n, it->second->lat);
            w = std::min(w, it->second->lon);
            e = std::max(e, it->second->lon);
        }
    }
    if (s > n) {
        m_message = "no ways in " + path.filename().string();
        return;
    }
    m_dataS = s;
    m_dataN = n;
    m_dataW = w;
    m_dataE = e;
    m_lat0 = (s + n) / 2;
    m_lon0 = (w + e) / 2;
    m_kx = 111320.0 * std::cos(m_lat0 * kPi / 180.0);
    m_lines.clear();
    m_labels.clear();
    m_markers.clear();
    for (const auto& el : m_data.elements) {
        if (el.type == te::osm::ElementType::Node && el.hasPos && el.tag("railway") == "buffer_stop") {
            m_markers.push_back({toLocal(el.lat, el.lon), {}, true});
        }
        if (el.type == te::osm::ElementType::Way && el.tag("railway") == "rail" && !el.tag("railway:track_ref").empty() && el.nodes.size() >= 2) {
            const auto it = nodes.find(el.nodes[el.nodes.size() / 2]);
            if (it != nodes.end()) m_markers.push_back({toLocal(it->second->lat, it->second->lon), std::string(el.tag("railway:track_ref")), false});
        }
    }
    for (const auto& el : m_data.elements) {
        if (el.type == te::osm::ElementType::Node && el.hasPos && !el.tag("name").empty() &&
            (el.tag("railway") == "station" || el.tag("railway") == "halt")) {
            m_labels.push_back({toLocal(el.lat, el.lon), std::string(el.tag("name"))});
        }
        if (el.type != te::osm::ElementType::Way) continue;
        Line line;
        line.color = colorOf(el, line.width, line.closed);
        if (line.color == 0) continue;
        line.lo = glm::dvec2(1e18);
        line.hi = glm::dvec2(-1e18);
        for (const te::i64 id : el.nodes) {
            const auto it = nodes.find(id);
            if (it == nodes.end()) continue;
            const glm::dvec2 p = toLocal(it->second->lat, it->second->lon);
            line.pts.push_back(p);
            line.lo = glm::min(line.lo, p);
            line.hi = glm::max(line.hi, p);
        }
        if (line.pts.size() >= 2) m_lines.push_back(std::move(line));
    }
    // Rails last: on top.
    std::stable_partition(m_lines.begin(), m_lines.end(), [](const Line& l) { return l.width < 2.f || l.color != IM_COL32(40, 40, 40, 255); });
    m_center = {0.0, 0.0};
    m_scale = 600.0 / std::max(1.0, std::max((e - w) * m_kx, (n - s) * 110540.0));
    m_polygon.clear();
    std::memset(m_name.data(), 0, m_name.size());
    std::strncpy(m_name.data(), stem.c_str(), m_name.size() - 1);
    const auto poly = m_assets / "osm" / (stem + ".geojson");
    if (std::filesystem::exists(poly)) loadPolygonFile(poly);
    loadNeighbors(stem);
    m_message = std::format("{}: {} elements", path.filename().string(), m_data.elements.size());
}

void GeneratorPanel::loadNeighbors(const std::string& ownStem) {
    m_neighbors.clear();
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(m_assets / "osm", ec)) {
        if (e.path().extension() != ".geojson" || e.path().stem().string() == ownStem) continue;
        auto p = te::osm::loadPolygonGeoJson(e.path());
        if (!p || p.value().lonLat.size() < 3) continue;
        Neighbor n;
        n.name = p.value().name.empty() ? e.path().stem().string() : p.value().name;
        n.lonLat = std::move(p.value().lonLat);
        for (const auto& [lon, lat] : n.lonLat) n.pts.push_back(toLocal(lat, lon));
        m_neighbors.push_back(std::move(n));
    }
}

glm::dvec2 GeneratorPanel::snapToNeighbors(glm::dvec2 p, double radius) const {
    double best = radius;
    glm::dvec2 result = p;
    for (const Neighbor& n : m_neighbors) {
        const std::size_t count = n.pts.size();
        for (std::size_t i = 0; i < count; ++i) {
            const double dv = glm::length(n.pts[i] - p);
            if (dv < best) {
                best = dv;
                result = n.pts[i];
            }
        }
    }
    if (best < radius) return result;
    for (const Neighbor& n : m_neighbors) {
        const std::size_t count = n.pts.size();
        for (std::size_t i = 0; i < count; ++i) {
            const glm::dvec2 a = n.pts[i], b = n.pts[(i + 1) % count];
            const glm::dvec2 ab = b - a;
            const double len2 = glm::dot(ab, ab);
            if (len2 <= 0.0) continue;
            const double t = std::clamp(glm::dot(p - a, ab) / len2, 0.0, 1.0);
            const glm::dvec2 q = a + ab * t;
            const double d = glm::length(q - p);
            if (d < best) {
                best = d;
                result = q;
            }
        }
    }
    return result;
}

void GeneratorPanel::loadPolygonFile(const std::filesystem::path& path) {
    auto p = te::osm::loadPolygonGeoJson(path);
    if (!p) {
        m_message = p.error().message;
        return;
    }
    m_polygon.clear();
    for (const auto& [lon, lat] : p.value().lonLat) m_polygon.push_back(toLocal(lat, lon));
    if (m_polygon.size() >= 3) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const auto& q : m_polygon) {
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
        m_center = (lo + hi) * 0.5;
        m_scale = std::clamp(700.0 / std::max(1.0, std::max(hi.x - lo.x, hi.y - lo.y)), 0.02, 20.0);
    }
    if (!p.value().name.empty()) {
        std::memset(m_name.data(), 0, m_name.size());
        std::strncpy(m_name.data(), p.value().name.c_str(), m_name.size() - 1);
    }
}

GeneratorPanel::Outcome GeneratorPanel::generate(const std::filesystem::path& stationsDir, const te::osm::PolygonFile& polygon,
                                                 const te::osm::OsmData& data) const {
    Outcome out;
    te::osm::GeneratorInput in;
    in.ringLonLat = polygon.lonLat;
    in.name = polygon.name.empty() ? std::string("station") : polygon.name;
    in.exitNames = polygon.exits;
    in.startTrack = m_startTrack.data();
    std::tie(in.lat0, in.lon0) = te::osm::polygonOrigin(in.ringLonLat);
    if (std::ifstream cf(stationsDir.parent_path() / "buildings" / "classes.txt", std::ios::binary); cf) {
        in.buildingClasses.assign(std::istreambuf_iterator<char>(cf), std::istreambuf_iterator<char>());
    }
    std::string terrainNote;
    m_genStage = 0;
    m_genTarget = 0.03f;
    in.terrain = loadTerrain(m_assets / "osm", te::osm::slugName(in.name), in.ringLonLat, in.lat0, in.lon0, m_downloadTerrain, m_genTarget, terrainNote);
    m_genStage = 1;
    m_genTarget = 0.36f;
    TE_LOG_INFO("generator", "heights: {} ({})", in.terrain.empty() ? "none" : "ready", terrainNote);
    const auto gen = te::osm::generateStation(data, in);
    TE_LOG_INFO("generator", "generateStation done, {} bytes", gen.text.size());
    m_genStage = 2;
    m_genTarget = 0.78f;
    for (const auto& w : gen.warnings) TE_LOG_WARN("generator", "{}", w);
    if (gen.text.empty()) {
        out.message = gen.warnings.empty() ? std::string("nothing generated") : gen.warnings.front();
        return out;
    }
    auto fresh = te::osm::canonicalStation(gen.text);
    if (!fresh) {
        out.message = "generated station does not load: " + fresh.error().message;
        return out;
    }
    const std::string stem = te::osm::slugName(in.name);
    out.stn = stationsDir / (stem + ".stn");
    for (const auto& f : te::world::scanModFiles(stationsDir, ".stn")) {
        if (f.stem() == stem) out.stn = f;
    }
    const auto genPath = std::filesystem::path(out.stn.string() + ".gen");
    constexpr std::string_view kHeader = "# Data (c) OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright)\n";
    std::string text = std::string(kHeader) + fresh.value();
    std::string how = "new";
    const auto current = readFile(out.stn);
    const auto base = readFile(genPath);
    if (current && base) {
        auto merged = te::osm::mergeRegenerated(*base, *current, gen.text);
        if (!merged) {
            out.message = "merge failed: " + merged.error().message;
            return out;
        }
        text = std::string(kHeader) + merged.value().text;
        const auto& m = merged.value();
        how = std::format("regenerated, kept {} manual records, removed {} deleted by hand; track: {}", m.added, m.removed,
                          m.keptTrack ? std::string("merge failed, track edited by hand kept (new track ignored)")
                                      : std::format("{} segments drawn by hand kept, {} deleted by hand left out", m.segmentsAdded,
                                                    m.segmentsRemoved));
    } else if (current) {
        const auto bak = std::filesystem::path(out.stn.string() + ".bak");
        writeFile(bak, *current);
        how = "replaced (no .gen base: old file kept as " + bak.filename().string() + ")";
    }
    m_genStage = 3;
    m_genTarget = 0.92f;
    if (!writeFile(out.stn, text) || !writeFile(genPath, fresh.value())) {
        out.message = "cannot write " + out.stn.string();
        return out;
    }
    out.ok = true;
    out.message = std::format("{} -> {} ({})\n{}", in.name, out.stn.filename().string(), how, gen.summary);
    out.message += in.terrain.empty() ? (terrainNote.empty() ? std::string("\nbez wysokości terenu") : "\n" + terrainNote)
                                      : std::format("\nteren: siatka {}x{} co {:.0f} m, wysokości z NMT GUGiK", in.terrain.nx, in.terrain.nz, in.terrain.cell);
    if (!gen.warnings.empty()) out.message += std::format("\n{} warning(s), first: {}", gen.warnings.size(), gen.warnings.front());
    return out;
}

GeneratorPanel::~GeneratorPanel() {
    if (m_previewJob.valid()) m_previewJob.wait();
    if (m_genJob.valid()) m_genJob.wait();
    if (m_fetch.joinable()) m_fetch.join();
}

std::vector<std::pair<double, double>> GeneratorPanel::ringLonLat() const {
    std::vector<std::pair<double, double>> ll;
    for (const auto& p : m_polygon) ll.push_back(toLonLat(p));
    return ll;
}

bool GeneratorPanel::dataCovers() const {
    if (m_data.elements.empty() || m_polygon.size() < 3) return false;
    for (const auto& [lon, lat] : ringLonLat()) {
        if (lon < m_dataW || lon > m_dataE || lat < m_dataS || lat > m_dataN) return false;
    }
    return true;
}

std::string GeneratorPanel::stationName() const {
    std::string name = m_name.data();
    while (!name.empty() && name.back() == ' ') name.pop_back();
    return name.empty() ? std::string("Nowa stacja") : name;
}

void GeneratorPanel::startFetch() {
    if (m_fetchState == 1) return;
    if (m_source == 0 && std::filesystem::exists(m_pbfPath)) {
        startPbfRead();
        return;
    }
    if (m_fetch.joinable()) m_fetch.join();
    static const bool curlReady = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    (void)curlReady;
    const std::string query = te::osm::overpassQuery(ringLonLat());
    const te::osm::GeoBox areaBox = te::osm::osmBoxes(ringLonLat()).area;
    m_fetchPath = m_assets / "osm" / (te::osm::slugName(stationName()) + ".json");
    m_fetchBytes = 0;
    m_fetchState = 1;
    m_fetch = std::thread([this, query, areaBox, path = m_fetchPath] {
        struct Server {
            const char* host;
            const char* api;
        };
        static const Server kServers[] = {{"overpass.private.coffee", "https://overpass.private.coffee/api/"},
                                          {"maps.mail.ru", "https://maps.mail.ru/osm/tools/overpass/api/"},
                                          {"overpass-api.de", "https://overpass-api.de/api/"}};
        struct Sink {
            std::string* body;
            std::atomic<long long>* bytes;
        };
        CURL* curl = curl_easy_init();
        std::string report;
        bool ok = false;
        bool saveFailed = false;
        const auto setup = [&](const std::string& url, std::string& body, Sink& sink, long timeout) {
            curl_easy_reset(curl);
            curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
            curl_easy_setopt(curl, CURLOPT_USERAGENT, "785editor/0.1 (railway simulator station editor)");
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout);
            curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT));
            sink = {&body, &m_fetchBytes};
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, +[](char* data, size_t size, size_t count, void* user) -> size_t {
                auto* sk = static_cast<Sink*>(user);
                sk->body->append(data, size * count);
                *sk->bytes = static_cast<long long>(sk->body->size());
                return size * count;
            });
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
        };
        std::vector<const Server*> order;
        std::vector<const Server*> down;
        for (const Server& server : kServers) {
            if (!curl) break;
            std::string body;
            Sink sink{};
            setup(std::string(server.api) + "status", body, sink, 12L);
            const CURLcode rc = curl_easy_perform(curl);
            long status = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            m_fetchBytes = 0;
            const bool noSlots = body.find(" 0 slots available now") != std::string::npos;
            if (rc == CURLE_OK && status == 200 && !noSlots) {
                order.push_back(&server);
            } else {
                down.push_back(&server);
                report += std::format("{}: {}; ", server.host, rc != CURLE_OK ? curl_easy_strerror(rc) : noSlots ? "brak wolnych miejsc" : std::format("status {}", status));
            }
        }
        if (order.empty()) order = down;
        for (const Server* server : order) {
            if (ok || !curl) break;
            for (int attempt = 0; attempt < 3 && !ok; ++attempt) {
                if (attempt > 0) std::this_thread::sleep_for(std::chrono::seconds(attempt == 1 ? 3 : 9));
                std::string body;
                Sink sink{};
                char* escaped = curl_easy_escape(curl, query.c_str(), static_cast<int>(query.size()));
                const std::string post = std::string("data=") + (escaped ? escaped : "");
                curl_free(escaped);
                setup(std::string(server->api) + "interpreter", body, sink, 150L);
                curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post.c_str());
                const CURLcode rc = curl_easy_perform(curl);
                long status = 0;
                curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
                if (rc == CURLE_OK && status == 200 && body.find("\"elements\"") != std::string::npos) {
                    std::error_code ec;
                    std::filesystem::create_directories(path.parent_path(), ec);
                    if (writeFile(path, body)) ok = true;
                    else saveFailed = true;
                    break;
                }
                const bool transient = rc != CURLE_OK || status == 500 || status == 502 || status == 503 || status == 504;
                report += std::format("{}: {}; ", server->host, rc != CURLE_OK ? curl_easy_strerror(rc) : std::format("odpowiedź {}", status));
                if (status == 429 || status == 403 || status == 406) report += "(limit lub blokada, bez ponawiania); ";
                if (!transient) break;
            }
        }
        if (!ok && !saveFailed && curl) {
            // Fallback: the official OSM API (map call, box only, no neighbouring stations); too dense a box is split into quarters.
            std::vector<std::string> pieces;
            std::set<std::string> seen;
            std::function<bool(const te::osm::GeoBox&, int)> tile = [&](const te::osm::GeoBox& b, int depth) -> bool {
                std::string body;
                Sink sink{};
                const std::string url = std::format("https://api.openstreetmap.org/api/0.6/map.json?bbox={:.6f},{:.6f},{:.6f},{:.6f}", b.west, b.south, b.east, b.north);
                setup(url, body, sink, 90L);
                const CURLcode rc = curl_easy_perform(curl);
                long status = 0;
                curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
                if (rc == CURLE_OK && status == 200) {
                    appendElements(body, pieces, seen);
                    return true;
                }
                if (rc == CURLE_OK && status == 400 && depth < 3) {
                    const double mlat = 0.5 * (b.south + b.north), mlon = 0.5 * (b.west + b.east);
                    bool all = true;
                    for (const te::osm::GeoBox& q : {te::osm::GeoBox{b.south, b.west, mlat, mlon}, te::osm::GeoBox{b.south, mlon, mlat, b.east},
                                                     te::osm::GeoBox{mlat, b.west, b.north, mlon}, te::osm::GeoBox{mlat, mlon, b.north, b.east}}) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(600));
                        all = tile(q, depth + 1) && all;
                    }
                    return all;
                }
                report += std::format("api.openstreetmap.org: {}; ", rc != CURLE_OK ? curl_easy_strerror(rc) : std::format("odpowiedź {}", status));
                return false;
            };
            if (tile(areaBox, 0) && !pieces.empty()) {
                std::string json = "{\"version\":0.6,\"generator\":\"osm-api\",\"elements\":[";
                for (std::size_t k = 0; k < pieces.size(); ++k) json += (k ? "," : "") + pieces[k];
                json += "]}";
                std::error_code ec;
                std::filesystem::create_directories(path.parent_path(), ec);
                if (writeFile(path, json)) ok = true;
                else saveFailed = true;
                TE_LOG_INFO("generator", "OSM API: {} elements (area only, no neighbouring stations)", pieces.size());
            }
        }
        if (curl) curl_easy_cleanup(curl);
        {
            std::lock_guard lock(m_fetchMutex);
            if (saveFailed) m_fetchError = "nie da się zapisać " + path.string();
            else if (ok) m_fetchError.clear();
            else m_fetchError = report + "Overpass i API OSM nie odpowiadają.";
        }
        m_fetchState = ok ? 2 : 3;
    });
}

void GeneratorPanel::pollFetch(std::optional<std::filesystem::path>&) {
    const int state = m_fetchState;
    if (state < 2) return;
    if (m_fetch.joinable()) m_fetch.join();
    m_fetchState = 0;
    if (state == 3) {
        std::lock_guard lock(m_fetchMutex);
        m_message = "Nie udało się pobrać danych OSM: " + m_fetchError;
        TE_LOG_WARN("generator", "{}", m_message);
        m_generateAfterFetch = false;
        m_pbfDialog = true;
        return;
    }
    const auto ring = ringLonLat();
    const std::string name = m_name.data();
    scanData();
    const auto it = std::find(m_dataFiles.begin(), m_dataFiles.end(), m_fetchPath);
    if (it == m_dataFiles.end()) {
        m_message = "Pobrany plik zniknął.";
        return;
    }
    m_selected = static_cast<int>(it - m_dataFiles.begin());
    loadData(static_cast<te::usize>(m_selected));
    m_polygon.clear();
    for (const auto& [lon, lat] : ring) m_polygon.push_back(toLocal(lat, lon));
    std::memset(m_name.data(), 0, m_name.size());
    std::strncpy(m_name.data(), name.c_str(), m_name.size() - 1);
    if (m_generateAfterFetch) {
        m_generateAfterFetch = false;
        m_runPending = 2;
    }
}

void GeneratorPanel::pollPreview() {
    std::size_t hash = m_polygon.size();
    for (const auto& p : m_polygon) hash = hash * 1000003u ^ std::hash<double>{}(p.x) ^ (std::hash<double>{}(p.y) << 1);
    hash ^= std::hash<const void*>{}(m_data.elements.data());
    const double now = ImGui::GetTime();
    if (hash != m_previewHash) {
        m_previewHash = hash;
        m_previewDue = now + 0.6;
    }
    if (m_previewJob.valid() && m_previewJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::vector<ExitPoint> fresh = m_previewJob.get();
        for (ExitPoint& e : fresh) {
            for (const ExitPoint& old : m_exits) {
                if (!old.name.empty() && glm::length(old.p - e.p) < 60.0) e.name = old.name;
            }
        }
        m_exits = std::move(fresh);
        m_selectedExit = -1;
    }
    if (m_previewDue < 0.0 || now < m_previewDue || m_previewJob.valid()) return;
    m_previewDue = -1.0;
    if (!dataCovers()) {
        m_exits.clear();
        return;
    }
    te::osm::GeneratorInput in;
    in.ringLonLat = ringLonLat();
    in.name = te::osm::asciiName(stationName());
    in.startTrack = m_startTrack.data();
    std::tie(in.lat0, in.lon0) = te::osm::polygonOrigin(in.ringLonLat);
    const double lat0 = m_lat0, lon0 = m_lon0, kx = m_kx;
    m_previewJob = std::async(std::launch::async, [in, data = &m_data, lat0, lon0, kx] {
        std::vector<ExitPoint> out;
        const auto gen = te::osm::generateStation(*data, in);
        auto st = te::world::parseStationFile(gen.text);
        if (!st) return out;
        const double kxg = 111320.0 * std::cos(in.lat0 * kPi / 180.0);
        for (const te::world::Connector& c : st.value().connectors) {
            glm::dvec3 mid(0.0);
            for (int k = 0; k < c.tracks; ++k) mid += st.value().net.endPosition(c.ends[static_cast<std::size_t>(k)]);
            mid /= static_cast<double>(std::max(1, c.tracks));
            const double lon = in.lon0 + mid.x / kxg, lat = in.lat0 - mid.z / 110540.0;
            ExitPoint e;
            e.p = {(lon - lon0) * kx, -(lat - lat0) * 110540.0};
            e.autoName = c.name;
            std::replace(e.autoName.begin(), e.autoName.end(), '_', ' ');
            e.tracks = c.tracks;
            out.push_back(std::move(e));
        }
        return out;
    });
}

void GeneratorPanel::runGenerate(std::optional<std::filesystem::path>&) {
    if (m_previewJob.valid()) m_previewJob.wait();
    te::osm::PolygonFile pf;
    pf.name = te::osm::asciiName(stationName());
    pf.lonLat = ringLonLat();
    if (m_genJob.valid()) return;
    m_genPolygon = pf;
    m_genStart = std::chrono::steady_clock::now();
    m_genJob = std::async(std::launch::async, [this, pf] { return generate(m_assets / "mods" / "stations", pf, m_data); });
}

void GeneratorPanel::finishGenerate(const Outcome& r, const te::osm::PolygonFile& pf, std::optional<std::filesystem::path>& result) {
    m_message = r.message;
    TE_LOG_INFO("generator", "generated in {:.1f} s", std::chrono::duration<double>(std::chrono::steady_clock::now() - m_genStart).count());
    if (!r.ok) return;
    if (auto st = te::world::loadStationFile(r.stn)) {
        te::world::StationFile& f = st.value();
        std::string title = stationName();
        std::replace(title.begin(), title.end(), ' ', '_');
        f.name = title;
        const auto [glat, glon] = te::osm::polygonOrigin(pf.lonLat);
        const double kxg = 111320.0 * std::cos(glat * kPi / 180.0);
        for (te::world::Connector& c : f.connectors) {
            glm::dvec3 mid(0.0);
            for (int k = 0; k < c.tracks; ++k) mid += f.net.endPosition(c.ends[static_cast<std::size_t>(k)]);
            mid /= static_cast<double>(std::max(1, c.tracks));
            const glm::dvec2 p = toLocal(glat - mid.z / 110540.0, glon + mid.x / kxg);
            const ExitPoint* best = nullptr;
            for (const ExitPoint& e : m_exits) {
                if (!e.name.empty() && glm::length(e.p - p) < 60.0 && (!best || glm::length(e.p - p) < glm::length(best->p - p))) best = &e;
            }
            if (best) {
                c.name = best->name;
                std::replace(c.name.begin(), c.name.end(), ' ', '_');
            }
        }
        if (const auto w = te::world::saveStationFile(r.stn, f); !w) m_message = w.error().message;
    }
    writeFile(m_assets / "osm" / (r.stn.stem().string() + ".geojson"), te::osm::formatPolygonGeoJson(pf));
    result = r.stn;
    m_open = false;
}

void GeneratorPanel::drawTiles(ImDrawList* dl, glm::dvec2 vlo, glm::dvec2 vhi, const std::function<ImVec2(glm::dvec2)>& toScreen) {
    if (m_background == 0 || m_lat0 == 0.0) return;
    if (!m_tiles) m_tiles = std::make_unique<MapTiles>(m_assets / "osm" / "tiles");
    m_tiles->update();
    const TileSource src = TileSource::Map;
    auto tileX = [](double lon, int n) { return (lon + 180.0) / 360.0 * n; };
    auto tileY = [&](double lat, int n) {
        const double r = lat * kPi / 180.0;
        return (1.0 - std::log(std::tan(r) + 1.0 / std::cos(r)) / kPi) * 0.5 * n;
    };
    auto lonOf = [](double x, int n) { return x / n * 360.0 - 180.0; };
    auto latOf = [&](double y, int n) { return std::atan(std::sinh(kPi * (1.0 - 2.0 * y / n))) * 180.0 / kPi; };
    const auto [lonMin, latMax] = toLonLat(vlo);
    const auto [lonMax, latMin] = toLonLat(vhi);
    int z = static_cast<int>(std::lround(std::log2(156543.03 * std::cos(m_lat0 * kPi / 180.0) * m_scale)));
    z = std::clamp(z, 2, MapTiles::maxZoom(src));
    int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    for (;; --z) {
        const int n = 1 << z;
        x0 = static_cast<int>(std::floor(tileX(lonMin, n)));
        x1 = static_cast<int>(std::floor(tileX(lonMax, n)));
        y0 = static_cast<int>(std::floor(tileY(latMax, n)));
        y1 = static_cast<int>(std::floor(tileY(latMin, n)));
        if ((x1 - x0 + 1) * (y1 - y0 + 1) <= 120 || z <= 2) break;
    }
    const int n = 1 << z;
    for (int ty = std::max(y0, 0); ty <= std::min(y1, n - 1); ++ty) {
        for (int tx = std::max(x0, 0); tx <= std::min(x1, n - 1); ++tx) {
            const ImVec2 a = toScreen(toLocal(latOf(ty, n), lonOf(tx, n)));
            const ImVec2 b = toScreen(toLocal(latOf(ty + 1, n), lonOf(tx + 1, n)));
            if (const unsigned tex = m_tiles->texture(src, z, tx, ty)) {
                dl->AddImage(static_cast<ImTextureID>(tex), a, b);
                continue;
            }
            for (int up = 1; up <= 6 && z - up >= 0; ++up) {
                const unsigned tex = m_tiles->cached(src, z - up, tx >> up, ty >> up);
                if (!tex) continue;
                const float k = 1.f / static_cast<float>(1 << up);
                const float u = static_cast<float>(tx - ((tx >> up) << up)) * k, v = static_cast<float>(ty - ((ty >> up) << up)) * k;
                dl->AddImage(static_cast<ImTextureID>(tex), a, b, {u, v}, {u + k, v + k});
                break;
            }
        }
    }
}

void GeneratorPanel::drawMap() {
    const ImVec2 size = ImGui::GetContentRegionAvail();
    const ImVec2 canvas{std::max(size.x, 200.f), std::max(size.y, 200.f)};
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("map", canvas, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(o, {o.x + canvas.x, o.y + canvas.y}, true);
    dl->AddRectFilled(o, {o.x + canvas.x, o.y + canvas.y}, IM_COL32(222, 218, 205, 255));
    const ImGuiIO& io = ImGui::GetIO();
    const glm::dvec2 half{canvas.x * 0.5, canvas.y * 0.5};
    auto toScreen = [&](glm::dvec2 p) {
        const glm::dvec2 s = (p - m_center) * m_scale + half;
        return ImVec2{o.x + static_cast<float>(s.x), o.y + static_cast<float>(s.y)};
    };
    auto toWorld = [&](ImVec2 s) { return (glm::dvec2{s.x - o.x, s.y - o.y} - half) / m_scale + m_center; };
    if (hovered && io.MouseWheel != 0.f) {
        const glm::dvec2 before = toWorld(io.MousePos);
        m_scale = std::clamp(m_scale * std::pow(1.2, static_cast<double>(io.MouseWheel)), 0.02, 20.0);
        m_center += before - toWorld(io.MousePos);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
        m_center -= glm::dvec2{io.MouseDelta.x, io.MouseDelta.y} / m_scale;
    }
    int hoverExit = -1;
    for (int i = 0; i < static_cast<int>(m_exits.size()); ++i) {
        const ImVec2 sp = toScreen(m_exits[static_cast<std::size_t>(i)].p);
        if (hovered && std::hypot(io.MousePos.x - sp.x, io.MousePos.y - sp.y) < 14.f) hoverExit = i;
    }
    if (hoverExit >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (hoverExit >= 0) {
            m_selectedExit = hoverExit;
            const ExitPoint& e = m_exits[static_cast<std::size_t>(hoverExit)];
            std::memset(m_exitName.data(), 0, m_exitName.size());
            std::strncpy(m_exitName.data(), (e.name.empty() ? e.autoName : e.name).c_str(), m_exitName.size() - 1);
        } else {
            m_polygon.push_back(snapToNeighbors(toWorld(io.MousePos), 12.0 / m_scale));
        }
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle) && !m_polygon.empty()) m_polygon.pop_back();

    const glm::dvec2 vlo = toWorld(o), vhi = toWorld({o.x + canvas.x, o.y + canvas.y});
    m_viewLo = vlo;
    m_viewHi = vhi;
    drawTiles(dl, vlo, vhi, toScreen);
    std::vector<ImVec2> pts;
    for (const Line& l : m_lines) {
        if (!m_showLines) break;
        if (l.hi.x < vlo.x || l.lo.x > vhi.x || l.hi.y < vlo.y || l.lo.y > vhi.y) continue;
        if ((l.hi.x - l.lo.x) * m_scale < 1.0 && (l.hi.y - l.lo.y) * m_scale < 1.0) continue;
        pts.clear();
        for (const auto& p : l.pts) pts.push_back(toScreen(p));
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), l.color, l.width,
                        static_cast<ImDrawFlags>(l.closed ? ImDrawFlags_Closed : ImDrawFlags_None));
    }
    if (m_scale > 0.25) {
        for (const Marker& mk : m_markers) {
            const ImVec2 sp = toScreen(mk.p);
            if (mk.buffer) {
                dl->AddRectFilled({sp.x - 5.f, sp.y - 5.f}, {sp.x + 5.f, sp.y + 5.f}, IM_COL32(200, 16, 46, 255));
                dl->AddRect({sp.x - 5.f, sp.y - 5.f}, {sp.x + 5.f, sp.y + 5.f}, IM_COL32(255, 255, 255, 255));
            } else if (m_scale > 0.6) {
                const ImVec2 ts = ImGui::CalcTextSize(mk.text.c_str());
                dl->AddRectFilled({sp.x - ts.x * 0.5f - 4.f, sp.y - ts.y * 0.5f - 1.f}, {sp.x + ts.x * 0.5f + 4.f, sp.y + ts.y * 0.5f + 1.f}, IM_COL32(18, 48, 90, 235));
                dl->AddText({sp.x - ts.x * 0.5f, sp.y - ts.y * 0.5f}, IM_COL32(244, 244, 239, 255), mk.text.c_str());
            }
        }
    }
    for (const Label& lb : m_labels) {
        const ImVec2 s = toScreen(lb.p);
        dl->AddCircleFilled(s, 4.f, IM_COL32(200, 30, 30, 255));
        dl->AddText({s.x + 6, s.y - 7}, IM_COL32(20, 20, 20, 255), lb.text.c_str());
    }
    for (const Neighbor& n : m_neighbors) {
        pts.clear();
        glm::dvec2 sum{0.0};
        for (const auto& p : n.pts) {
            pts.push_back(toScreen(p));
            sum += p;
        }
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(40, 110, 200, 255), 2.f, ImDrawFlags_Closed);
        const ImVec2 c = toScreen(sum / static_cast<double>(n.pts.size()));
        const ImVec2 ts = ImGui::CalcTextSize(n.name.c_str());
        dl->AddText({c.x - ts.x * 0.5f, c.y - ts.y * 0.5f}, IM_COL32(20, 60, 140, 255), n.name.c_str());
    }
    if (!m_polygon.empty()) {
        pts.clear();
        for (const auto& p : m_polygon) pts.push_back(toScreen(p));
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(220, 40, 160, 255), 2.5f,
                        static_cast<ImDrawFlags>(pts.size() >= 3 ? ImDrawFlags_Closed : ImDrawFlags_None));
        for (const ImVec2& p : pts) dl->AddCircleFilled(p, 4.f, IM_COL32(220, 40, 160, 255));
    }
    for (int i = 0; i < static_cast<int>(m_exits.size()); ++i) {
        const ExitPoint& e = m_exits[static_cast<std::size_t>(i)];
        const ImVec2 sp = toScreen(e.p);
        const bool sel = i == m_selectedExit;
        dl->AddCircleFilled(sp, sel ? 11.f : 9.f, IM_COL32(242, 194, 0, 255));
        dl->AddCircle(sp, sel ? 11.f : 9.f, IM_COL32(18, 48, 90, 255), 0, 2.f);
        const std::string name = e.name.empty() ? e.autoName : e.name;
        const ImVec2 ts = ui::displayFont()->CalcTextSizeA(18.f, FLT_MAX, 0.f, name.c_str());
        const ImVec2 t0{sp.x + 14.f, sp.y - ts.y * 0.5f};
        dl->AddRectFilled({t0.x - 5.f, t0.y - 2.f}, {t0.x + ts.x + 5.f, t0.y + ts.y + 2.f}, IM_COL32(18, 48, 90, 235));
        dl->AddText(ui::displayFont(), 18.f, t0, IM_COL32(244, 244, 239, 255), name.c_str());
    }
    // Scale bar.
    const double barM = std::pow(10.0, std::floor(std::log10(150.0 / m_scale)));
    const float barPx = static_cast<float>(barM * m_scale);
    const ImVec2 b0{o.x + 12, o.y + canvas.y - 16};
    dl->AddLine(b0, {b0.x + barPx, b0.y}, IM_COL32(0, 0, 0, 255), 2.f);
    dl->AddText({b0.x, b0.y - 16}, IM_COL32(0, 0, 0, 255), std::format("{:.0f} m", barM).c_str());
    if (m_background != 0) {
        const char* credit = MapTiles::attribution(TileSource::Map);
        const ImVec2 ts = ImGui::CalcTextSize(credit);
        const ImVec2 c0{o.x + canvas.x - ts.x - 10.f, o.y + canvas.y - ts.y - 6.f};
        dl->AddRectFilled({c0.x - 4.f, c0.y - 2.f}, {o.x + canvas.x, o.y + canvas.y}, IM_COL32(255, 255, 255, 200));
        dl->AddText(c0, IM_COL32(20, 20, 20, 255), credit);
    }
    dl->PopClipRect();
}

std::optional<std::filesystem::path> GeneratorPanel::draw() {
    if (!m_open) return std::nullopt;
    std::optional<std::filesystem::path> result;
    pollFetch(result);
    if (result) return result;
    pollPreview();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float panel = std::clamp(screen.x * 0.26f, 380.f, 460.f);
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (m_lat0 == 0.0) {
        m_lat0 = m_newLat;
        m_lon0 = m_newLon;
        m_kx = 111320.0 * std::cos(m_lat0 * kPi / 180.0);
        m_center = glm::dvec2(0.0);
    }

    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({panel, screen.y});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24.f, 24.f});
    if (ImGui::Begin("##generator_panel", nullptr, kFlags)) {
        const float inner = panel - 48.f;
        ui::display("Nowa stacja", 44.f, ui::kSignWhite);
        ui::display("z OpenStreetMap", 20.f, ui::kConcrete);
        ImGui::BeginChild("##gen_scroll", {0.f, -214.f}, ImGuiChildFlags_None);
        const float cw = ImGui::GetContentRegionAvail().x - 2.f;
        ui::heading("Dane OSM");
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
        for (te::usize i = 0; i < m_dataFiles.size(); ++i) {
            std::string label = m_dataFiles[i].filename().string();
            label = label.substr(0, label.find('.'));
            ImGui::PushID(static_cast<int>(i));
            if (ui::menuRow(label.c_str(), nullptr, cw, ui::RowStyle::Panel, true, static_cast<int>(i) == m_selected) &&
                static_cast<int>(i) != m_selected) {
                m_selected = static_cast<int>(i);
                loadData(i);
            }
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        if (m_dataFiles.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextWrapped("Brak plików w assets/osm.");
            ImGui::PopStyleColor();
        }
        ImGui::Dummy({0.f, 6.f});
        if (ui::textLink("Odśwież listę")) scanData();

        ui::heading("Stacja");
        auto field = [&](const char* name, char* buf, std::size_t size, const char* hint) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextUnformatted(name);
            ImGui::PopStyleColor();
            ImGui::SetNextItemWidth(cw);
            ImGui::PushID(name);
            ImGui::InputTextWithHint("##v", hint, buf, size);
            ImGui::PopID();
            ImGui::Dummy({0.f, 4.f});
        };
        field("Nazwa", m_name.data(), m_name.size(), "");
        field("Tor startowy", m_startTrack.data(), m_startTrack.size(), "1");

        ui::heading("Dane OSM");
        {
            const float half2 = (cw - 8.f) / 2.f;
            if (ui::tile("Plik OSM", half2, 40.f, m_source == 0)) {
                m_source = 0;
                saveSource();
            }
            ImGui::SameLine(0.f, 8.f);
            if (ui::tile("Internet", half2, 40.f, m_source == 1)) {
                m_source = 1;
                saveSource();
            }
            ImGui::Dummy({0.f, 4.f});
            if (m_source == 0) {
                if (ui::tile("Wybierz plik .osm.pbf…", cw, 40.f, false)) {
                    if (const std::string f = pickPbf(); !f.empty()) {
                        m_pbfPath = f;
                        saveSource();
                    }
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
                if (m_pbfPath.empty()) ImGui::TextWrapped("Brak pliku. Pobierz ekstrakt regionu z Geofabrik (patrz docs/tools).");
                else ImGui::TextWrapped("%s", m_pbfPath.c_str());
                ImGui::PopStyleColor();
            } else {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
                ImGui::TextWrapped("Overpass: serwery publiczne bywają przeciążone. Lepiej użyć pliku.");
                ImGui::PopStyleColor();
            }
            ImGui::Dummy({0.f, 4.f});
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
        ImGui::TextWrapped("© współtwórcy OpenStreetMap, ODbL");
        ImGui::PopStyleColor();
        ui::heading("Mapa");
        const float half = (cw - 8.f) / 2.f;
        if (ui::tile("Brak", half, 40.f, m_background == 0)) m_background = 0;
        ImGui::SameLine(0.f, 8.f);
        if (ui::tile("Mapa", half, 40.f, m_background == 1)) m_background = 1;
        ImGui::Dummy({0.f, 6.f});
        if (ui::tile("Linie z pliku OSM", cw, 40.f, m_showLines)) m_showLines = !m_showLines;
        if (m_tiles) {
            const std::string err = m_tiles->lastError();
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            if (m_tiles->busy()) ImGui::ProgressBar(-1.f * static_cast<float>(ImGui::GetTime()), {-1.f, 14.f}, "Pobieranie mapy…");
            else if (!err.empty()) ImGui::TextWrapped("Mapa: %s", err.c_str());
            ImGui::PopStyleColor();
        }

        ui::heading("Obrys stacji");
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kSignWhite);
        ImGui::Text("Punkty: %zu", m_polygon.size());
        ImGui::PopStyleColor();
        ImGui::SameLine(0.f, 20.f);
        if (!m_polygon.empty() && ui::textLink("Cofnij punkt")) m_polygon.pop_back();
        ImGui::SameLine(0.f, 20.f);
        if (!m_polygon.empty() && ui::textLink("Wyczyść")) m_polygon.clear();
        if (!m_exits.empty()) {
            ui::heading("Wyjazdy");
            for (int i = 0; i < static_cast<int>(m_exits.size()); ++i) {
                ExitPoint& e = m_exits[static_cast<std::size_t>(i)];
                ImGui::PushID(i + 500);
                const std::string label = std::format("{}  ({} tor{})", e.name.empty() ? e.autoName : e.name, e.tracks, e.tracks == 2 ? "y" : "");
                if (ui::tile(label.c_str(), cw, 36.f, i == m_selectedExit)) {
                    m_selectedExit = i;
                    std::memset(m_exitName.data(), 0, m_exitName.size());
                    std::strncpy(m_exitName.data(), (e.name.empty() ? e.autoName : e.name).c_str(), m_exitName.size() - 1);
                }
                ImGui::Dummy({0.f, 4.f});
                ImGui::PopID();
            }
            if (m_selectedExit >= 0 && m_selectedExit < static_cast<int>(m_exits.size())) {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
                ImGui::TextUnformatted("Dokąd prowadzi");
                ImGui::PopStyleColor();
                ImGui::SetNextItemWidth(cw);
                if (ImGui::InputText("##exitname", m_exitName.data(), m_exitName.size())) m_exits[static_cast<std::size_t>(m_selectedExit)].name = m_exitName.data();
            }
        } else if (m_previewJob.valid() || m_previewDue >= 0.0) {
            ImGui::Dummy({0.f, 6.f});
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextUnformatted("Szukanie wyjazdów…");
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();

        ImGui::Dummy({0.f, 6.f});
        ImGui::BeginChild("##gen_msg", {0.f, 54.f}, ImGuiChildFlags_None);
        if (!m_message.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::PushTextWrapPos(inner);
            ImGui::TextUnformatted(m_message.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
        ImGui::SetCursorPosY(screen.y - 24.f - 62.f - 34.f);
        const bool busy = m_fetchState == 1;
        if (busy) {
            ImGui::SetCursorPosY(screen.y - 24.f - 62.f - 34.f - 26.f);
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kPoster);
            if (m_source == 0) ImGui::Text("Czytanie pliku OSM… %d%%", static_cast<int>(m_fetchProgress.load() * 100.f));
            else ImGui::Text("Pobieranie danych OSM… %.1f MB", static_cast<double>(m_fetchBytes.load()) / 1048576.0);
            ImGui::PopStyleColor();
            ui::busyOverlay(m_source == 0 ? std::format("Czytanie pliku OSM… {}%", static_cast<int>(m_fetchProgress.load() * 100.f)).c_str()
                                          : std::format("Pobieranie danych OSM… {:.1f} MB", static_cast<double>(m_fetchBytes.load()) / 1048576.0).c_str());
        }
        ImGui::SetCursorPosY(screen.y - 24.f - 62.f - 34.f - 26.f);
        ImGui::Checkbox("Pobierz wysokości terenu (NMT GUGiK, ok. 2 MB)", &m_downloadTerrain);
        ImGui::SetCursorPosY(screen.y - 24.f - 62.f - 34.f);
        if (ui::bigButton(busy ? "Pobieranie…" : "Generuj", {inner, 62.f}, m_polygon.size() >= 3 && !busy)) {
            if (dataCovers()) {
                m_runPending = 2;
            } else {
                m_generateAfterFetch = true;
                m_message.clear();
                startFetch();
            }
        }
        ImGui::Dummy({0.f, 8.f});
        if (ui::textLink("Zamknij")) m_open = false;
    }
    if (m_pbfDialog) {
        ImGui::OpenPopup("Brak danych OSM");
        m_pbfDialog = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("Brak danych OSM", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(460.f);
        ImGui::TextUnformatted("Nie udało się pobrać danych OSM z Internetu: ani z Overpass, ani z API OpenStreetMap nie przyszła odpowiedź.");
        ImGui::Dummy({0.f, 4.f});
        ImGui::TextUnformatted("Pobierz plik .osm.pbf regionu z download.geofabrik.de (np. kraj lub województwo, w którym leży stacja), a potem wybierz go poniżej. Plik pobierasz raz na region.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0.f, 6.f});
#ifdef _WIN32
        if (ImGui::Button("Otwórz stronę Geofabrik")) ShellExecuteW(nullptr, L"open", L"https://download.geofabrik.de/", nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::SameLine();
#endif
        if (ImGui::Button("Wybierz plik .osm.pbf…")) {
            if (const std::string f = pickPbf(); !f.empty()) {
                m_pbfPath = f;
                m_source = 0;
                saveSource();
                m_message = "Wybrano plik OSM. Kliknij Generuj.";
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Zamknij")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::SetNextWindowPos({panel, 0.f});
    ImGui::SetNextWindowSize({screen.x - panel, screen.y});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(222, 218, 205, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    if (ImGui::Begin("##generator_map", nullptr, kFlags | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar)) drawMap();
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (m_runPending > 0 || m_genJob.valid()) {
        const double secs = m_genJob.valid() ? std::chrono::duration<double>(std::chrono::steady_clock::now() - m_genStart).count() : 0.0;
        static constexpr const char* kStages[] = {"Wysokości terenu (NMT GUGiK)", "Tory, perony i budynki z OSM", "Scalanie z poprzednią wersją", "Zapis plików stacji"};
        if (!m_genJob.valid()) m_genShown = 0.f;
        const float target = m_genJob.valid() ? m_genTarget.load() : 0.01f;
        m_genShown += (target - m_genShown) * std::min(1.f, ImGui::GetIO().DeltaTime * 3.f);
        const int stage = std::clamp(m_genStage.load(), 0, 3);
        const std::string detail = std::format("Etap {} z 4: {}  ·  {:.0f} s", stage + 1, kStages[stage], secs);
        ui::busyOverlay(std::format("Generowanie stacji {}", stationName()).c_str(), m_genShown, detail.c_str());
        if (m_runPending > 0 && --m_runPending == 0) runGenerate(result);
        if (m_genJob.valid() && m_genJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const Outcome r = m_genJob.get();
            finishGenerate(r, m_genPolygon, result);
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput) m_open = false;
    return result;
}

} // namespace game
