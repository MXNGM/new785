#include "generator_panel.hpp"

#include <cfloat>

#include "te/core/log.hpp"
#include "te/osm/station_generator.hpp"
#include "te/osm/station_merge.hpp"
#include "te/world/mods.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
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

} // namespace

void GeneratorPanel::setAssetsDir(std::filesystem::path assets) {
    m_assets = std::move(assets);
    scanData();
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
    m_lat0 = (s + n) / 2;
    m_lon0 = (w + e) / 2;
    m_kx = 111320.0 * std::cos(m_lat0 * kPi / 180.0);
    m_lines.clear();
    m_labels.clear();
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
    m_message = std::format("{}: {} elements", path.filename().string(), m_data.elements.size());
}

void GeneratorPanel::loadPolygonFile(const std::filesystem::path& path) {
    auto p = te::osm::loadPolygonGeoJson(path);
    if (!p) {
        m_message = p.error().message;
        return;
    }
    m_polygon.clear();
    for (const auto& [lon, lat] : p.value().lonLat) m_polygon.push_back(toLocal(lat, lon));
    if (!p.value().name.empty()) {
        std::memset(m_name.data(), 0, m_name.size());
        std::strncpy(m_name.data(), p.value().name.c_str(), m_name.size() - 1);
    }
    std::string ex;
    for (const auto& [k, v] : p.value().exits) ex += (ex.empty() ? "" : "; ") + k + "=" + v;
    std::memset(m_exitsBuf.data(), 0, m_exitsBuf.size());
    std::strncpy(m_exitsBuf.data(), ex.c_str(), m_exitsBuf.size() - 1);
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
    const auto gen = te::osm::generateStation(data, in);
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
    if (!writeFile(out.stn, text) || !writeFile(genPath, fresh.value())) {
        out.message = "cannot write " + out.stn.string();
        return out;
    }
    out.ok = true;
    out.message = std::format("{} -> {} ({})\n{}", in.name, out.stn.filename().string(), how, gen.summary);
    if (!gen.warnings.empty()) out.message += std::format("\n{} warning(s), first: {}", gen.warnings.size(), gen.warnings.front());
    return out;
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
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) m_polygon.push_back(toWorld(io.MousePos));
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle) && !m_polygon.empty()) m_polygon.pop_back();

    const glm::dvec2 vlo = toWorld(o), vhi = toWorld({o.x + canvas.x, o.y + canvas.y});
    std::vector<ImVec2> pts;
    for (const Line& l : m_lines) {
        if (l.hi.x < vlo.x || l.lo.x > vhi.x || l.hi.y < vlo.y || l.lo.y > vhi.y) continue;
        if ((l.hi.x - l.lo.x) * m_scale < 1.0 && (l.hi.y - l.lo.y) * m_scale < 1.0) continue;
        pts.clear();
        for (const auto& p : l.pts) pts.push_back(toScreen(p));
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), l.color, l.width,
                        static_cast<ImDrawFlags>(l.closed ? ImDrawFlags_Closed : ImDrawFlags_None));
    }
    for (const Label& lb : m_labels) {
        const ImVec2 s = toScreen(lb.p);
        dl->AddCircleFilled(s, 4.f, IM_COL32(200, 30, 30, 255));
        dl->AddText({s.x + 6, s.y - 7}, IM_COL32(20, 20, 20, 255), lb.text.c_str());
    }
    if (!m_polygon.empty()) {
        pts.clear();
        for (const auto& p : m_polygon) pts.push_back(toScreen(p));
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(220, 40, 160, 255), 2.5f,
                        static_cast<ImDrawFlags>(pts.size() >= 3 ? ImDrawFlags_Closed : ImDrawFlags_None));
        for (const ImVec2& p : pts) dl->AddCircleFilled(p, 4.f, IM_COL32(220, 40, 160, 255));
    }
    // Scale bar.
    const double barM = std::pow(10.0, std::floor(std::log10(150.0 / m_scale)));
    const float barPx = static_cast<float>(barM * m_scale);
    const ImVec2 b0{o.x + 12, o.y + canvas.y - 16};
    dl->AddLine(b0, {b0.x + barPx, b0.y}, IM_COL32(0, 0, 0, 255), 2.f);
    dl->AddText({b0.x, b0.y - 16}, IM_COL32(0, 0, 0, 255), std::format("{:.0f} m", barM).c_str());
    dl->PopClipRect();
}

std::optional<std::filesystem::path> GeneratorPanel::draw() {
    if (!m_open) return std::nullopt;
    std::optional<std::filesystem::path> result;
    ImGui::SetNextWindowSize({std::min(900.f, ImGui::GetIO().DisplaySize.x - 550.f), 700}, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos({530, 20}, ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints({600, 400}, {FLT_MAX, FLT_MAX});
    if (!ImGui::Begin("New station from OSM", &m_open)) {
        ImGui::End();
        return result;
    }
    const std::string current = m_selected >= 0 && m_selected < static_cast<int>(m_dataFiles.size())
                                    ? m_dataFiles[static_cast<te::usize>(m_selected)].filename().string()
                                    : std::string("(pick assets/osm/*.json.gz)");
    ImGui::SetNextItemWidth(260);
    if (ImGui::BeginCombo("OSM data", current.c_str())) {
        for (te::usize i = 0; i < m_dataFiles.size(); ++i) {
            if (ImGui::Selectable(m_dataFiles[i].filename().string().c_str(), static_cast<int>(i) == m_selected)) {
                m_selected = static_cast<int>(i);
                loadData(i);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Rescan")) scanData();
    ImGui::SetNextItemWidth(200);
    ImGui::InputText("Name", m_name.data(), m_name.size());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(50);
    ImGui::InputText("Start track", m_startTrack.data(), m_startTrack.size());
    ImGui::SetNextItemWidth(420);
    ImGui::InputText("Exit names", m_exitsBuf.data(), m_exitsBuf.size());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Connector names by direction: N=Dabrowa Gornicza; S=Sosnowiec (or SW:137=...)");
    ImGui::TextDisabled("LMB: add point   MMB: remove last   RMB drag: pan   wheel: zoom   points: %zu", m_polygon.size());
    if (ImGui::Button("Clear polygon")) m_polygon.clear();
    ImGui::SameLine();
    ImGui::BeginDisabled(m_polygon.size() < 3);
    if (ImGui::Button("Overpass query")) {
        std::vector<std::pair<double, double>> ll;
        for (const auto& p : m_polygon) ll.push_back(toLonLat(p));
        m_query = te::osm::overpassQuery(ll);
        ImGui::SetClipboardText(m_query.c_str());
        m_message = "Overpass query copied: run it on overpass-api.de, save the answer as assets/osm/<name>.json.gz";
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(m_data.elements.empty());
    if (ImGui::Button("Generate")) {
        te::osm::PolygonFile pf;
        pf.name = m_name.data();
        for (const auto& p : m_polygon) pf.lonLat.push_back(toLonLat(p));
        std::string_view ex = m_exitsBuf.data();
        while (!ex.empty()) {
            const auto semi = ex.find(';');
            std::string_view item = ex.substr(0, semi);
            ex = semi == std::string_view::npos ? std::string_view{} : ex.substr(semi + 1);
            const auto eq = item.find('=');
            if (eq == std::string_view::npos) continue;
            auto trim = [](std::string_view s) {
                while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
                while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
                return std::string(s);
            };
            std::string k = trim(item.substr(0, eq));
            for (char& c : k) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            pf.exits.emplace_back(k, trim(item.substr(eq + 1)));
        }
        const Outcome r = generate(m_assets / "mods" / "stations", pf, m_data);
        m_message = r.message;
        if (r.ok) {
            writeFile(m_assets / "osm" / (r.stn.stem().string() + ".geojson"), te::osm::formatPolygonGeoJson(pf));
            result = r.stn;
        }
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if (!m_message.empty()) ImGui::TextWrapped("%s", m_message.c_str());
    if (m_data.elements.empty()) {
        ImGui::TextWrapped("No data loaded. For a new area: give its centre and size, copy the Overpass query, run it on "
                           "overpass-api.de (the editor has no network access) and save the answer as assets/osm/<name>.json.gz.");
        ImGui::SetNextItemWidth(260);
        ImGui::InputDouble("Centre lat", &m_newLat, 0.0, 0.0, "%.6f");
        ImGui::SetNextItemWidth(260);
        ImGui::InputDouble("Centre lon", &m_newLon, 0.0, 0.0, "%.6f");
        ImGui::SetNextItemWidth(260);
        ImGui::InputDouble("Half size [m]", &m_newHalf, 0.0, 0.0, "%.0f");
        if (ImGui::Button("Copy Overpass query for this area")) {
            const double dlat = m_newHalf / 110540.0, dlon = m_newHalf / (111320.0 * std::cos(m_newLat * kPi / 180.0));
            m_query = te::osm::overpassQuery({{m_newLon - dlon, m_newLat - dlat}, {m_newLon + dlon, m_newLat - dlat},
                                              {m_newLon + dlon, m_newLat + dlat}, {m_newLon - dlon, m_newLat + dlat}});
            ImGui::SetClipboardText(m_query.c_str());
            m_message = "Overpass query copied.";
        }
    } else {
        drawMap();
    }
    ImGui::End();
    return result;
}

} // namespace game
