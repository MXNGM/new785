#include "new_journey.hpp"

#include "ui_theme.hpp"

#include "te/dyn/vehicle_io.hpp"
#include "te/world/station_file.hpp"
#include "te/world/world_file.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <numeric>

namespace game {
namespace {

constexpr ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
constexpr ImU32 kMapBg = IM_COL32(8, 22, 44, 255);
constexpr ImU32 kTrack = IM_COL32(154, 160, 166, 255);
constexpr ImU32 kPlatform = IM_COL32(70, 80, 94, 255);
constexpr ImU32 kWagon = IM_COL32(244, 244, 239, 255);
constexpr ImU32 kPreview = IM_COL32(242, 194, 0, 120);

glm::dvec2 xz(const glm::dvec3& p) { return {p.x, p.z}; }

std::string decimal(double v, int digits) {
    std::string s = std::format("{:.{}f}", v, digits);
    std::replace(s.begin(), s.end(), '.', ',');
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

} // namespace

void NewJourney::setStations(std::vector<LauncherStation> stations) {
    m_stations = std::move(stations);
    m_info.clear();
    m_station = 0;
    m_placed = false;
    m_viewFitted = false;
}

void NewJourney::setWorlds(std::vector<LauncherStation> worlds) {
    m_worlds = std::move(worlds);
    std::erase_if(m_info, [](const auto& kv) { return kv.first.starts_with("w:"); });
}

void NewJourney::refresh(std::vector<LauncherStation> stations, std::vector<LauncherStation> worlds) {
    const auto& items = list();
    const std::string stem = m_station >= 0 && m_station < static_cast<int>(items.size()) ? items[static_cast<std::size_t>(m_station)].stem : std::string();
    const int mode = m_mode;
    setStations(std::move(stations));
    setWorlds(std::move(worlds));
    m_mode = mode == 1 && m_worlds.empty() ? 0 : mode;
    if (!stem.empty()) select(stem);
    else if (!list().empty()) select(list().front().stem);
}

void NewJourney::setMode(int mode) {
    if (mode == m_mode || (mode == 1 && m_worlds.empty())) return;
    m_mode = mode;
    m_station = 0;
    if (!list().empty()) select(list().front().stem);
}

void NewJourney::select(const std::string& stem) {
    const auto& items = list();
    const auto it = std::find_if(items.begin(), items.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    if (it != items.end()) m_station = static_cast<int>(it - items.begin());
    m_error.clear();
    m_viewFitted = false;
    m_started = true;
    if (!m_vehicles || items.empty()) return;
    const StationInfo& st = current();
    m_skinOf.resize(m_consist.size());
    m_engineOf.resize(m_consist.size());
    m_airOf.resize(m_consist.size());
    m_genOf.resize(m_consist.size());
    m_gbxOf.resize(m_consist.size());
    m_tmOf.resize(m_consist.size());
    for (std::size_t k = m_consist.size(); k-- > 0;) {
        const auto d = m_vehicles->find(m_consist[k]);
        if (d != m_vehicles->end() && std::abs(d->second.gauge - st.gauge) <= 0.01) continue;
        m_consist.erase(m_consist.begin() + static_cast<std::ptrdiff_t>(k));
        m_skinOf.erase(m_skinOf.begin() + static_cast<std::ptrdiff_t>(k));
        m_engineOf.erase(m_engineOf.begin() + static_cast<std::ptrdiff_t>(k));
        m_airOf.erase(m_airOf.begin() + static_cast<std::ptrdiff_t>(k));
        m_genOf.erase(m_genOf.begin() + static_cast<std::ptrdiff_t>(k));
        m_gbxOf.erase(m_gbxOf.begin() + static_cast<std::ptrdiff_t>(k));
        m_tmOf.erase(m_tmOf.begin() + static_cast<std::ptrdiff_t>(k));
    }
    if (m_consist.empty()) {
        std::string loco, wagon;
        for (const auto& [id, def] : *m_vehicles) {
            if (std::abs(def.gauge - st.gauge) > 0.01) continue;
            if (def.powered() && loco.empty()) loco = id;
            if (!def.powered() && wagon.empty()) wagon = id;
        }
        if (!loco.empty()) m_consist.push_back(loco);
        if (!wagon.empty()) m_consist.insert(m_consist.end(), 4, wagon);
        m_skinOf.assign(m_consist.size(), std::string{});
        m_engineOf.assign(m_consist.size(), std::string{});
        m_airOf.assign(m_consist.size(), std::string{});
        m_genOf.assign(m_consist.size(), std::string{});
        m_gbxOf.assign(m_consist.size(), std::string{});
        m_tmOf.assign(m_consist.size(), std::string{});
        m_sel = m_consist.empty() ? -1 : 0;
    }
    autoPlace();
}

NewJourney::StationInfo& NewJourney::current() {
    const auto& items = list();
    const std::string& stem = items[static_cast<std::size_t>(std::clamp(m_station, 0, static_cast<int>(items.size()) - 1))].stem;
    return info(m_mode == 1 ? "w:" + stem : stem);
}

NewJourney::StationInfo& NewJourney::info(const std::string& key) {
    StationInfo& st = m_info[key];
    if (st.loaded) return st;
    st.loaded = true;
    const bool world = key.starts_with("w:");
    const std::string stem = world ? key.substr(2) : key;
    const auto& items = world ? m_worlds : m_stations;
    const auto it = std::find_if(items.begin(), items.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    if (it == items.end()) {
        st.error = world ? "Nie ma tego świata." : "Nie ma tej stacji.";
        return st;
    }
    std::vector<te::world::Connector> connectors;
    if (world) {
        auto w = te::world::loadWorldFile(it->file);
        if (!w) {
            st.error = w.error().message;
            return st;
        }
        std::vector<te::world::StationFile> files;
        for (const te::world::WorldTile& t : w.value().tiles) {
            const auto sf = std::find_if(m_stations.begin(), m_stations.end(), [&](const LauncherStation& s) { return s.stem == t.station; });
            if (sf == m_stations.end()) {
                st.error = "Brak stacji " + t.station + ".";
                return st;
            }
            auto f = te::world::loadStationFile(sf->file);
            if (!f) {
                st.error = f.error().message;
                return st;
            }
            files.push_back(std::move(f).value());
        }
        auto aw = te::world::assembleWorld(w.value(), std::move(files));
        if (!aw) {
            st.error = aw.error().message;
            return st;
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
            return st;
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
    return st;
}

std::string NewJourney::vehicleLabel(const std::string& stem) const {
    if (!m_vehicles) return stem;
    const auto it = m_vehicles->find(stem);
    if (it == m_vehicles->end()) return stem;
    return it->second.label.empty() ? it->second.name : it->second.label;
}

bool NewJourney::hasLoco() const {
    return m_vehicles && std::any_of(m_consist.begin(), m_consist.end(), [&](const std::string& v) {
               const auto it = m_vehicles->find(v);
               return it != m_vehicles->end() && it->second.powered();
           });
}

bool NewJourney::layout(const StationInfo& st, te::rail::TrackPosition front, std::vector<Span>* spans) const {
    if (!m_vehicles || m_consist.empty() || front.segment >= st.net.segments().size()) return false;
    if (std::abs(st.net.segment(front.segment).gauge - st.gauge) > 0.01) return false;
    te::rail::TrackPosition pos = front;
    double previous = 0.0;
    for (std::size_t i = 0; i < m_consist.size(); ++i) {
        const auto it = m_vehicles->find(m_consist[i]);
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

bool NewJourney::autoPlace() {
    m_placed = false;
    StationInfo& st = current();
    if (!st.error.empty() || m_consist.empty()) return false;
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
        for (const double f : {0.5, 0.85, 0.15}) {
            for (const te::i8 dir : {te::i8{1}, te::i8{-1}}) candidates.push_back({id, len * f, dir});
        }
    }
    for (const te::rail::TrackPosition& c : candidates) {
        if (layout(st, c, nullptr)) {
            m_front = c;
            m_placed = true;
            return true;
        }
    }
    return false;
}

void NewJourney::consistChanged() {
    m_error.clear();
    if (m_placed && layout(current(), m_front, nullptr)) return;
    autoPlace();
}

void NewJourney::fitView() {
    const StationInfo& st = current();
    if (st.lines.empty()) return;
    m_center = (st.lo + st.hi) * 0.5;
    const glm::dvec2 extent = glm::max(st.hi - st.lo, glm::dvec2(50.0));
    m_scale = std::min((m_mapSize.x - 60.0) / extent.x, (m_mapSize.y - 140.0) / extent.y);
    if (!(m_scale > 0.0)) m_scale = 1.0;
    m_viewFitted = true;
}

glm::vec2 NewJourney::toScreen(const glm::dvec2& p) const {
    const glm::dvec2 s = (p - m_center) * m_scale;
    return m_mapOrigin + m_mapSize * 0.5f + glm::vec2(s);
}

glm::dvec2 NewJourney::toWorld(const glm::vec2& p) const {
    return m_center + glm::dvec2(p - m_mapOrigin - m_mapSize * 0.5f) / m_scale;
}

void NewJourney::drawStations(float width, float height) {
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
    if (ImGui::Begin("##journey_stations", nullptr, kPanel | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        ImGui::SetCursorPos({32.f, 30.f});
        ui::display("Nowa jazda", 50.f, ui::kSignWhite);
        ImGui::SetCursorPos({32.f, ImGui::GetCursorPosY() + 10.f});
        if (m_worlds.empty()) {
            ui::display("Stacja", 22.f, ui::kConcrete);
        } else {
            const float half = (width - 72.f) * 0.5f;
            if (ui::tile("Stacje", half, 38.f, m_mode == 0)) setMode(0);
            ImGui::SameLine(0.f, 8.f);
            if (ui::tile("Światy", half, 38.f, m_mode == 1)) setMode(1);
        }
        ImGui::Dummy({0.f, 10.f});
        ImGui::SetCursorPosX(16.f);
        ImGui::BeginChild("##list", {width - 16.f, -70.f}, ImGuiChildFlags_None);
        for (int i = 0; i < static_cast<int>(list().size()); ++i) {
            const LauncherStation& s = list()[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            if (ui::menuRow(s.name.c_str(), nullptr, width - 32.f, ui::RowStyle::Panel, true, i == m_station) && i != m_station) select(s.stem);
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SetCursorPos({32.f, height - 46.f});
        if (ui::textLink("Wróć do menu")) m_back = true;
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void NewJourney::drawMap(float x, float width, float height) {
    StationInfo& st = current();
    ImGui::SetNextWindowPos({x, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kMapBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    if (ImGui::Begin("##journey_map", nullptr, kPanel | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse)) {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        m_mapOrigin = {origin.x, origin.y};
        m_mapSize = {width, height};
        if (!m_viewFitted) {
            fitView();
            std::vector<Span> spans;
            if (m_placed && layout(st, m_front, &spans) && !spans.empty()) {
                const glm::dvec2 a = spans.front().a, b = spans.back().b;
                m_center = (a + b) * 0.5;
                const double reach = std::max(glm::length(a - b) * 3.0, 450.0);
                m_scale = std::max(m_scale, std::min(width, height) / reach);
            }
        }
        ImGui::InvisibleButton("##canvas", {width, height}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (hovered && io.MouseWheel != 0.f) {
            const glm::vec2 mouse{io.MousePos.x, io.MousePos.y};
            const glm::dvec2 before = toWorld(mouse);
            m_scale = std::clamp(m_scale * std::pow(1.2, io.MouseWheel), 0.02, 40.0);
            m_center += before - toWorld(mouse);
        }
        if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) m_center -= glm::dvec2(io.MouseDelta.x, io.MouseDelta.y) / m_scale;
        for (const te::world::PlatformPiece& p : st.platforms) {
            const glm::dvec2 a{p.x0, p.z0}, b{p.x1, p.z1};
            const double len = glm::length(b - a);
            if (len < 1e-6) continue;
            const glm::dvec2 n = glm::dvec2(-(b - a).y, (b - a).x) / len * (p.width * 0.5);
            const glm::vec2 q[4] = {toScreen(a + n), toScreen(b + n), toScreen(b - n), toScreen(a - n)};
            dl->AddQuadFilled({q[0].x, q[0].y}, {q[1].x, q[1].y}, {q[2].x, q[2].y}, {q[3].x, q[3].y}, kPlatform);
        }
        const float lineWidth = std::clamp(static_cast<float>(m_scale) * 1.4f, 1.2f, 3.f);
        for (const auto& line : st.lines) {
            for (std::size_t i = 1; i < line.size(); ++i) {
                const glm::vec2 a = toScreen(line[i - 1]), b = toScreen(line[i]);
                dl->AddLine({a.x, a.y}, {b.x, b.y}, kTrack, lineWidth);
            }
        }
        const float trainWidth = std::clamp(static_cast<float>(m_scale) * 3.2f, 5.f, 14.f);
        auto drawTrain = [&](const std::vector<Span>& spans, bool preview) {
            for (const Span& v : spans) {
                const glm::vec2 a = toScreen(v.a), b = toScreen(v.b);
                const glm::vec2 d = glm::length(b - a) > 3.f ? glm::normalize(b - a) * 1.f : glm::vec2(0.f);
                const ImU32 c = preview ? kPreview : v.powered ? ui::kPoster : kWagon;
                dl->AddLine({a.x + d.x, a.y + d.y}, {b.x - d.x, b.y - d.y}, c, trainWidth);
            }
            if (!spans.empty()) frontArrow(dl, toScreen(spans.front().a), toScreen(spans.front().b), preview ? kPreview : ui::kPoster);
        };
        if (m_placed) {
            std::vector<Span> spans;
            if (layout(st, m_front, &spans)) drawTrain(spans, false);
        }
        bool hoverValid = false;
        bool hoverTrack = false;
        te::rail::TrackPosition hover{};
        if (hovered && st.error.empty() && !m_consist.empty()) {
            const glm::dvec2 w = toWorld({io.MousePos.x, io.MousePos.y});
            if (const auto near = st.net.nearest({w.x, 0.0, w.y}, 14.0 / m_scale)) {
                hoverTrack = true;
                hover = {near->segment, near->s, m_placed ? m_front.direction : te::i8{1}};
                std::vector<Span> spans;
                hoverValid = layout(st, hover, &spans);
                const glm::vec2 p = toScreen(xz(st.net.worldPosition(hover)));
                dl->AddCircle({p.x, p.y}, 7.f, hoverValid ? ui::kPoster : ui::kSignal, 0, 2.f);
                if (hoverValid) drawTrain(spans, true);
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            if (hoverValid) {
                m_front = hover;
                m_placed = true;
                m_error.clear();
            } else if (hoverTrack) {
                m_error = "Tu skład się nie zmieści.";
            }
        }
        ImGui::SetCursorScreenPos({origin.x + 20.f, origin.y + height - 64.f});
        const bool flip = ui::tile("Obróć", 120.f, 44.f) || ImGui::IsKeyPressed(ImGuiKey_R, false);
        if (flip && m_placed) {
            te::rail::TrackPosition flipped = m_front;
            flipped.direction = static_cast<te::i8>(-flipped.direction);
            if (layout(st, flipped, nullptr)) m_front = flipped;
            else m_error = "Po obróceniu skład się nie zmieści.";
        }
        ImGui::SetCursorScreenPos({origin.x + 150.f, origin.y + height - 64.f});
        if (ui::tile(m_mode == 1 ? "Cały świat" : "Cała stacja", 160.f, 44.f)) fitView();
        ImGui::SetCursorScreenPos({origin.x + 20.f, origin.y + 18.f});
        ui::display("Kliknij tor, aby postawić skład", 22.f, IM_COL32(244, 244, 239, 150));
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void NewJourney::drawPanel(float x, float width, float height, JourneyAction& action) {
    StationInfo& st = current();
    ImGui::SetNextWindowPos({x, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {26.f, 26.f});
    if (ImGui::Begin("##journey_panel", nullptr, kPanel | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        const LauncherStation& s = list()[static_cast<std::size_t>(m_station)];
        const float inner = width - 52.f;
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float size = 38.f;
            const ImVec2 t = ui::displayFont()->CalcTextSizeA(size, FLT_MAX, 0.f, s.name.c_str());
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b{a.x + std::min(inner, t.x + 52.f), a.y + t.y + 24.f};
            dl->AddRectFilled(a, b, ui::kNavy);
            dl->AddRect({a.x + 5.f, a.y + 5.f}, {b.x - 5.f, b.y - 5.f}, ui::kSignWhite, 0.f, 2.f);
            dl->AddText(ui::displayFont(), size, {a.x + 26.f, a.y + 12.f}, ui::kSignWhite, s.name.c_str());
            ImGui::Dummy({inner, b.y - a.y + 10.f});
        }
        if (!st.error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kSignal);
            ImGui::TextWrapped("%s", st.error.c_str());
            ImGui::PopStyleColor();
        } else {
            auto stat = [&](const char* name, const std::string& value) {
                ImGui::BeginGroup();
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
                ImGui::TextUnformatted(name);
                ImGui::PopStyleColor();
                ui::display(value.c_str(), 26.f, ui::kSignWhite);
                ImGui::EndGroup();
                ImGui::SameLine(0.f, 30.f);
            };
            stat("Tory", decimal(st.trackKm, 1) + " km");
            stat("Zwrotnice", std::to_string(st.switches));
            stat("Perony", std::to_string(static_cast<int>(std::lround(st.platformM))) + " m");
            if (st.tiles > 0) stat("Kafle", std::to_string(st.tiles));
            ImGui::NewLine();
            if (!st.exits.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
                ImGui::TextWrapped("Wyjazdy: %s", st.exits.c_str());
                ImGui::PopStyleColor();
            }
        }
        {
            const char* steps[] = {"1  Świat", "2  Skład", "3  Start"};
            const float sw = (inner - 2.f * 6.f) / 3.f;
            for (int t = 0; t < 3; ++t) {
                if (t) ImGui::SameLine(0.f, 6.f);
                if (ui::tile(steps[t], sw, 36.f, m_step == t)) m_step = t;
            }
            ImGui::Dummy({0.f, 4.f});
        }
        const float footer = 176.f;
        ImGui::BeginChild("##consist", {0.f, -footer}, ImGuiChildFlags_None);
        const float cw = ImGui::GetContentRegionAvail().x - 2.f;
        m_skinOf.resize(m_consist.size());
        m_engineOf.resize(m_consist.size());
        m_airOf.resize(m_consist.size());
        m_genOf.resize(m_consist.size());
        m_gbxOf.resize(m_consist.size());
        m_tmOf.resize(m_consist.size());
        if (m_sel >= static_cast<int>(m_consist.size())) m_sel = static_cast<int>(m_consist.size()) - 1;
        double length = 0.0, mass = 0.0;
        for (const std::string& v : m_consist) {
            if (const auto it = m_vehicles->find(v); it != m_vehicles->end()) {
                length += it->second.length;
                mass += it->second.mass / 1000.0;
            }
        }
        if (m_step == 0) {
            ui::heading("1  Świat");
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextWrapped("Wybierz stację albo świat z listy po lewej, potem przejdź do składu.");
            ImGui::PopStyleColor();
        }
        bool changed = false;
        if (m_step == 1) {
        ui::heading("2  Skład");
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
        if (m_consist.empty()) ImGui::TextUnformatted("Pusty. Dodaj pojazdy poniżej.");
        else ImGui::Text("%zu pojazdów, %s m, %s t", m_consist.size(), decimal(length, 0).c_str(), decimal(mass, 0).c_str());
        ImGui::PopStyleColor();
        ImGui::Dummy({0.f, 4.f});
        auto skinLabel = [&](std::size_t k) -> std::string {
            const auto sk = m_skins ? m_skins->find(m_consist[k]) : decltype(m_skins->end()){};
            if (!m_skins || sk == m_skins->end() || sk->second.empty()) return {};
            const auto cur = std::find_if(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == m_skinOf[k]; });
            const te::assets::SkinEntry& e = cur == sk->second.end() ? sk->second.front() : *cur;
            return e.number.empty() ? e.stem : e.number;
        };
        const float rowH = 30.f;
        const float listH = std::min(static_cast<float>(m_consist.size()) * (rowH + 3.f) + 4.f, 210.f);
        ImGui::BeginChild("##slots", {cw, listH}, ImGuiChildFlags_None);
        for (std::size_t k = 0; k < m_consist.size() && !changed; ++k) {
            ImGui::PushID(static_cast<int>(k));
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const auto def = m_vehicles->find(m_consist[k]);
            const bool powered = def != m_vehicles->end() && def->second.powered();
            const bool sel = static_cast<int>(k) == m_sel;
            const float rw = ImGui::GetContentRegionAvail().x;
            ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + rw, p.y + rowH}, sel ? IM_COL32(244, 194, 0, 45) : IM_COL32(244, 244, 239, 12));
            ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + 4.f, p.y + rowH}, powered ? ui::kPoster : kWagon);
            if (ImGui::InvisibleButton("##row", {rw - 124.f, rowH})) m_sel = static_cast<int>(k);
            std::string text = std::format("{}  {}", k + 1, vehicleLabel(m_consist[k]));
            if (const std::string sl = skinLabel(k); !sl.empty()) text += "  |  " + sl;
            if (!m_engineOf[k].empty()) {
                text += "  |  " + m_engineOf[k];
                if (def != m_vehicles->end() && m_engines) {
                    if (const auto e = m_engines->find(m_engineOf[k]); e != m_engines->end() && !te::dyn::engineWarning(def->second, e->second).empty()) text += "  !";
                }
            }
            ImGui::GetWindowDrawList()->AddText(ui::textFont(), 19.f, {p.x + 14.f, p.y + 5.f}, ui::kSignWhite, text.c_str());
            ImGui::SetCursorScreenPos({p.x + rw - 118.f, p.y + 2.f});
            if (ui::chip("##up", "<") && k > 0) {
                std::swap(m_consist[k], m_consist[k - 1]);
                std::swap(m_skinOf[k], m_skinOf[k - 1]);
                std::swap(m_engineOf[k], m_engineOf[k - 1]);
                std::swap(m_airOf[k], m_airOf[k - 1]);
                std::swap(m_genOf[k], m_genOf[k - 1]);
                std::swap(m_gbxOf[k], m_gbxOf[k - 1]);
                std::swap(m_tmOf[k], m_tmOf[k - 1]);
                m_sel = static_cast<int>(k) - 1;
                changed = true;
            }
            ImGui::SameLine(0.f, 3.f);
            if (ui::chip("##plus", "+") && !changed) {
                m_consist.insert(m_consist.begin() + static_cast<std::ptrdiff_t>(k), m_consist[k]);
                m_skinOf.insert(m_skinOf.begin() + static_cast<std::ptrdiff_t>(k), m_skinOf[k]);
                m_engineOf.insert(m_engineOf.begin() + static_cast<std::ptrdiff_t>(k), m_engineOf[k]);
                m_airOf.insert(m_airOf.begin() + static_cast<std::ptrdiff_t>(k), m_airOf[k]);
                m_genOf.insert(m_genOf.begin() + static_cast<std::ptrdiff_t>(k), m_genOf[k]);
                m_gbxOf.insert(m_gbxOf.begin() + static_cast<std::ptrdiff_t>(k), m_gbxOf[k]);
                m_tmOf.insert(m_tmOf.begin() + static_cast<std::ptrdiff_t>(k), m_tmOf[k]);
                changed = true;
            }
            ImGui::SameLine(0.f, 3.f);
            if (ui::chip("##del", "×") && !changed) {
                m_consist.erase(m_consist.begin() + static_cast<std::ptrdiff_t>(k));
                m_skinOf.erase(m_skinOf.begin() + static_cast<std::ptrdiff_t>(k));
                m_engineOf.erase(m_engineOf.begin() + static_cast<std::ptrdiff_t>(k));
                m_airOf.erase(m_airOf.begin() + static_cast<std::ptrdiff_t>(k));
                m_genOf.erase(m_genOf.begin() + static_cast<std::ptrdiff_t>(k));
                m_gbxOf.erase(m_gbxOf.begin() + static_cast<std::ptrdiff_t>(k));
                m_tmOf.erase(m_tmOf.begin() + static_cast<std::ptrdiff_t>(k));
                changed = true;
            }
            ImGui::SetCursorScreenPos({p.x, p.y + rowH + 3.f});
            ImGui::Dummy({0.f, 0.f});
            ImGui::PopID();
        }
        ImGui::EndChild();

        if (!changed && m_sel >= 0 && m_sel < static_cast<int>(m_consist.size())) {
            const std::size_t k = static_cast<std::size_t>(m_sel);
            const auto def = m_vehicles->find(m_consist[k]);
            ImGui::Dummy({0.f, 6.f});
            if (ImGui::CollapsingHeader(("Pojazd " + std::to_string(k + 1) + ": " + vehicleLabel(m_consist[k])).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* tabs[] = {"Wygląd", "Napęd", "Hamulec", "Ładunek"};
            const float tw = (cw - 3.f * 6.f) / 4.f;
            for (int t = 0; t < 4; ++t) {
                if (t) ImGui::SameLine(0.f, 6.f);
                if (ui::tile(tabs[t], tw, 34.f, m_tab == t)) m_tab = t;
            }
            ImGui::Dummy({0.f, 4.f});
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            if (m_tab == 0) {
                const auto sk = m_skins ? m_skins->find(m_consist[k]) : decltype(m_skins->end()){};
                if (m_skins && sk != m_skins->end() && !sk->second.empty()) {
                    const auto cur = std::find_if(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == m_skinOf[k]; });
                    const te::assets::SkinEntry& shown = cur == sk->second.end() ? sk->second.front() : *cur;
                    ImGui::TextUnformatted("Malowanie");
                    ImGui::SetNextItemWidth(cw);
                    if (ImGui::BeginCombo("##skin", (shown.number.empty() ? shown.stem : shown.number + "  " + shown.stem).c_str())) {
                        for (const te::assets::SkinEntry& e : sk->second) {
                            if (ImGui::Selectable((e.number.empty() ? e.stem : e.number + "  " + e.stem).c_str(), &e == &shown)) m_skinOf[k] = e.stem;
                        }
                        ImGui::EndCombo();
                    }
                    if (ImGui::SmallButton("Zastosuj do wszystkich takich pojazdów")) {
                        for (std::size_t o = 0; o < m_consist.size(); ++o) {
                            if (m_consist[o] == m_consist[k]) m_skinOf[o] = m_skinOf[k];
                        }
                    }
                } else {
                    ImGui::TextUnformatted("Ten pojazd ma jedno malowanie.");
                }
            } else if (m_tab == 1) {
                if (def != m_vehicles->end() && def->second.diesel.present) {
                    ImGui::TextUnformatted("Silnik");
                    ImGui::SetNextItemWidth(cw);
                    if (ImGui::BeginCombo("##engine", m_engineOf[k].empty() ? "oryginalny" : m_engineOf[k].c_str())) {
                        if (ImGui::Selectable("oryginalny", m_engineOf[k].empty())) m_engineOf[k].clear();
                        if (m_engines) {
                            for (const auto& [name, e] : *m_engines) {
                                if (ImGui::Selectable(name.c_str(), name == m_engineOf[k])) m_engineOf[k] = name;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    if (def->second.diesel.engineless && m_engineOf[k].empty()) {
                        ImGui::PushStyleColor(ImGuiCol_Text, ui::kSignal);
                        ImGui::TextWrapped("Ten pojazd nie ma silnika: bez wybranego silnika nie ruszy.");
                        ImGui::PopStyleColor();
                    }
                    if (!m_engineOf[k].empty() && m_engines) {
                        if (const auto e = m_engines->find(m_engineOf[k]); e != m_engines->end()) {
                            if (const std::string w = te::dyn::engineWarning(def->second, e->second); !w.empty()) {
                                ImGui::PushStyleColor(ImGuiCol_Text, ui::kPoster);
                                ImGui::TextWrapped("Uwaga: %s", w.c_str());
                                ImGui::PopStyleColor();
                            }
                        }
                    }
                    auto pick = [&](const char* label, const char* id, std::string& chosen, const std::map<std::string, te::dyn::EngineDef>* list) {
                        ImGui::TextUnformatted(label);
                        if (!list || list->empty()) {
                            ImGui::TextUnformatted("  brak w assets/mods/engines");
                            return;
                        }
                        ImGui::SetNextItemWidth(cw);
                        if (ImGui::BeginCombo(id, chosen.empty() ? "oryginalna" : chosen.c_str())) {
                            if (ImGui::Selectable("oryginalna", chosen.empty())) chosen.clear();
                            for (const auto& [name, e] : *list) {
                                if (ImGui::Selectable(name.c_str(), name == chosen)) chosen = name;
                            }
                            ImGui::EndCombo();
                        }
                    };
                    pick("Prądnica", "##gen", m_genOf[k], m_generators);
                    if (!m_genOf[k].empty() && m_generators) {
                        const auto g = m_generators->find(m_genOf[k]);
                        const te::dyn::EngineDef* used = nullptr;
                        if (m_engines && !m_engineOf[k].empty()) {
                            if (const auto e = m_engines->find(m_engineOf[k]); e != m_engines->end()) used = &e->second;
                        }
                        if (g != m_generators->end()) {
                            if (const std::string w = te::dyn::generatorWarning(def->second, used, g->second); !w.empty()) {
                                ImGui::PushStyleColor(ImGuiCol_Text, ui::kPoster);
                                ImGui::TextWrapped("Uwaga: %s", w.c_str());
                                ImGui::PopStyleColor();
                            }
                        }
                    }
                    pick("Skrzynia biegów", "##gbx", m_gbxOf[k], m_gearboxes);
                    pick("Silniki trakcyjne", "##tm", m_tmOf[k], m_tractionMotors);
                    if (!m_tmOf[k].empty() && m_tractionMotors) {
                        if (const auto tm = m_tractionMotors->find(m_tmOf[k]); tm != m_tractionMotors->end()) {
                            const te::dyn::EngineDef* eng = nullptr;
                            const te::dyn::EngineDef* gen = nullptr;
                            if (m_engines && !m_engineOf[k].empty()) {
                                if (const auto e = m_engines->find(m_engineOf[k]); e != m_engines->end()) eng = &e->second;
                            }
                            if (m_generators && !m_genOf[k].empty()) {
                                if (const auto g = m_generators->find(m_genOf[k]); g != m_generators->end()) gen = &g->second;
                            }
                            if (const std::string w = te::dyn::tractionMotorWarning(def->second, eng, gen, tm->second); !w.empty()) {
                                ImGui::PushStyleColor(ImGuiCol_Text, ui::kPoster);
                                ImGui::TextWrapped("Uwaga: %s", w.c_str());
                                ImGui::PopStyleColor();
                            }
                        }
                    }
                } else {
                    ImGui::TextUnformatted("Pojazd bez napędu spalinowego.");
                }
            } else if (m_tab == 2) {
                const auto air = def != m_vehicles->end() ? def->second.air : te::dyn::AirBrakeDef{};
                const bool isLoco = air.mainVolume > 0.0 || air.driverValve != te::dyn::DriverValve::None;
                if (def != m_vehicles->end() && (isLoco || air.distributor != te::dyn::Distributor::None)) {
                    te::dyn::AirCondition cond = te::dyn::parseAirCondition(m_airOf[k]);
                    bool edited = false;
                    auto percent = [&](const char* label, double& value, double lo, double hi, bool inverted) {
                        float shown = static_cast<float>((inverted ? value : value) * 100.0);
                        ImGui::TextUnformatted(label);
                        ImGui::SetNextItemWidth(cw);
                        if (ImGui::SliderFloat((std::string("##") + label).c_str(), &shown, static_cast<float>(lo * 100.0), static_cast<float>(hi * 100.0), "%.0f %%")) {
                            value = static_cast<double>(shown) / 100.0;
                            edited = true;
                        }
                    };
                    percent("Zużycie klocków", cond.padWear, 0.0, 1.0, false);
                    percent("Szczelność cylindrów", cond.cylinder, 0.9, 1.0, false);
                    percent("Szczelność PG", cond.pipe, 0.9, 1.0, false);
                    if (isLoco) percent("Szczelność ZG", cond.main, 0.9, 1.0, false);
                    percent("Szczelność ZP", cond.aux, 0.9, 1.0, false);
                    float mainL = static_cast<float>(cond.mainL > 0.0 ? cond.mainL : air.mainVolume);
                    float auxL = static_cast<float>(cond.auxL > 0.0 ? cond.auxL : air.auxVolume);
                    if (isLoco) {
                        ImGui::TextUnformatted("Pojemność ZG");
                        ImGui::SetNextItemWidth(cw);
                        if (ImGui::SliderFloat("##zg", &mainL, 200.f, 2000.f, "%.0f l")) {
                            cond.mainL = static_cast<double>(mainL);
                            edited = true;
                        }
                    }
                    ImGui::TextUnformatted("Pojemność ZP");
                    ImGui::SetNextItemWidth(cw);
                    if (ImGui::SliderFloat("##zp", &auxL, 20.f, isLoco ? 300.f : 200.f, "%.0f l")) {
                        cond.auxL = static_cast<double>(auxL);
                        edited = true;
                    }
                    if (edited) m_airOf[k] = te::dyn::formatAirCondition(cond);
                    if (ImGui::SmallButton("Przywróć ustawienia pojazdu")) m_airOf[k].clear();
                } else {
                    ImGui::TextUnformatted("Ten pojazd nie ma hamulca pneumatycznego.");
                }
            } else {
                ImGui::TextUnformatted("Ładunek: wkrótce.");
            }
            ImGui::PopStyleColor();
            }
        }

        if (ImGui::CollapsingHeader("Dodaj pojazd", ImGuiTreeNodeFlags_DefaultOpen)) {
        int tileIndex = 0;
        const float tileW = (cw - 8.f) * 0.5f;
        for (const auto& [id, def] : *m_vehicles) {
            if (std::abs(def.gauge - st.gauge) > 0.01) continue;
            const std::string label = "+ " + vehicleLabel(id);
            ImGui::PushID(id.c_str());
            if (tileIndex % 2 == 1) ImGui::SameLine(0.f, 8.f);
            if (ui::tile(label.c_str(), tileW, 44.f) && !changed) {
                if (def.powered() && !hasLoco()) {
                    m_consist.insert(m_consist.begin(), id);
                    m_skinOf.insert(m_skinOf.begin(), std::string{});
                    m_engineOf.insert(m_engineOf.begin(), std::string{});
                    m_airOf.insert(m_airOf.begin(), std::string{});
                    m_genOf.insert(m_genOf.begin(), std::string{});
                    m_gbxOf.insert(m_gbxOf.begin(), std::string{});
                    m_tmOf.insert(m_tmOf.begin(), std::string{});
                    m_sel = 0;
                } else {
                    m_consist.push_back(id);
                    m_skinOf.emplace_back();
                    m_engineOf.emplace_back();
                    m_airOf.emplace_back();
                    m_genOf.emplace_back();
                    m_gbxOf.emplace_back();
                    m_tmOf.emplace_back();
                    m_sel = static_cast<int>(m_consist.size()) - 1;
                }
                changed = true;
            }
            ImGui::PopID();
            ++tileIndex;
        }
        }
        if (!m_consist.empty()) {
            ImGui::Dummy({0.f, 6.f});
            if (ui::textLink("Wyczyść skład") && !changed) {
                m_consist.clear();
                m_skinOf.clear();
                m_engineOf.clear();
                m_airOf.clear();
                m_genOf.clear();
                m_gbxOf.clear();
                m_tmOf.clear();
                m_sel = -1;
                changed = true;
            }
        }
        if (changed) consistChanged();
        }
        if (m_step == 2) {
            ui::heading("3  Start");
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextWrapped("Kliknij tor na mapie, żeby postawić skład; Obróć zmienia kierunek.");
            ImGui::PopStyleColor();
            const float half = (cw - 8.f) * 0.5f;
            if (ui::tile("W kabinie", half, 44.f, m_cab)) m_cab = true;
            ImGui::SameLine(0.f, 8.f);
            if (ui::tile("Z zewnątrz", half, 44.f, !m_cab)) m_cab = false;
            if (ui::tile("Bez gracza: skład tylko stoi, swobodna kamera", cw, 44.f, m_noPlayer)) m_noPlayer = !m_noPlayer;
        }
        ImGui::EndChild();
        ImGui::Dummy({0.f, 8.f});
        std::string problem = m_error;
        if (problem.empty() && !st.error.empty()) problem = "Stacja się nie wczytała.";
        if (problem.empty() && !hasLoco() && !m_noPlayer) problem = "Dodaj lokomotywę.";
        if (problem.empty() && m_consist.empty()) problem = "Dodaj pojazdy.";
        if (problem.empty() && !m_placed) problem = "Skład nie mieści się na torach. Skróć go.";
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kSignal);
        ImGui::TextUnformatted(problem.c_str());
        ImGui::PopStyleColor();
        ImGui::Dummy({0.f, 8.f});
        const bool ready = st.error.empty() && (hasLoco() || m_noPlayer) && !m_consist.empty() && m_placed;
        if (m_step < 2) {
            if (ui::bigButton("Dalej", {inner, 62.f}, st.error.empty())) ++m_step;
        } else if (ui::bigButton("Jedź", {inner, 62.f}, ready)) {
            m_scenario = {};
            if (m_mode == 1) m_scenario.world = s.stem;
            else m_scenario.station = s.stem;
            te::world::ScenarioConsist c;
            c.front = m_front;
            c.vehicles = m_consist;
            for (std::size_t k = 0; k < m_consist.size(); ++k) {
                std::string skin = k < m_skinOf.size() ? m_skinOf[k] : std::string{};
                const auto sk = m_skins ? m_skins->find(m_consist[k]) : decltype(m_skins->end()){};
                if (!m_skins || sk == m_skins->end() || std::none_of(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == skin; })) skin.clear();
                c.skins.push_back(std::move(skin));
                std::string eng = k < m_engineOf.size() ? m_engineOf[k] : std::string{};
                if (!m_engines || !m_engines->contains(eng)) eng.clear();
                c.engines.push_back(std::move(eng));
                c.air.push_back(k < m_airOf.size() ? m_airOf[k] : std::string{});
                std::string gen = k < m_genOf.size() ? m_genOf[k] : std::string{};
                if (!m_generators || !m_generators->contains(gen)) gen.clear();
                c.generators.push_back(std::move(gen));
                std::string gbx = k < m_gbxOf.size() ? m_gbxOf[k] : std::string{};
                if (!m_gearboxes || !m_gearboxes->contains(gbx)) gbx.clear();
                c.gearboxes.push_back(std::move(gbx));
                std::string tm = k < m_tmOf.size() ? m_tmOf[k] : std::string{};
                if (!m_tractionMotors || !m_tractionMotors->contains(tm)) tm.clear();
                c.tractionMotors.push_back(std::move(tm));
            }
            c.player = !m_noPlayer;
            c.handbrake = m_noPlayer;
            m_scenario.noPlayer = m_noPlayer;
            m_scenario.consists.push_back(std::move(c));
            action = JourneyAction::Play;
        }
        ImGui::Dummy({0.f, 8.f});
        if (ui::textLink("Zaawansowane")) action = JourneyAction::Advanced;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

JourneyAction NewJourney::draw() {
    JourneyAction action = JourneyAction::None;
    if (m_stations.empty() || !m_vehicles) return JourneyAction::Back;
    m_station = std::clamp(m_station, 0, static_cast<int>(list().size()) - 1);
    if (!m_started) select(list()[static_cast<std::size_t>(m_station)].stem);
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float listWidth = std::clamp(screen.x * 0.2f, 300.f, 400.f);
    const float panel = std::clamp(screen.x * 0.28f, 400.f, 520.f);
    drawStations(listWidth, screen.y);
    drawMap(listWidth, std::max(100.f, screen.x - listWidth - panel), screen.y);
    drawPanel(screen.x - panel, panel, screen.y, action);
    if (m_back || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) action = JourneyAction::Back;
    m_back = false;
    return action;
}

} // namespace game
