#include "world_creator.hpp"

#include "ui_theme.hpp"

#include "te/osm/station_generator.hpp"
#include "te/world/mods.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <format>

namespace game {
namespace {

constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
constexpr ImU32 kMapBg = IM_COL32(8, 22, 44, 255);
constexpr ImU32 kTrack = IM_COL32(154, 160, 166, 255);
constexpr ImU32 kLinked = IM_COL32(120, 200, 140, 255);

glm::dvec2 xz(const glm::dvec3& p) { return {p.x, p.z}; }

void setText(std::array<char, 64>& buf, const std::string& text) {
    buf.fill('\0');
    std::strncpy(buf.data(), text.c_str(), buf.size() - 1);
}

std::string displayName(std::string s) {
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}

std::string fileStem(const std::string& name) {
    std::string out;
    for (const char c : te::osm::asciiName(name)) {
        const auto u = static_cast<unsigned char>(c);
        out += std::isalnum(u) ? static_cast<char>(std::tolower(u)) : '_';
    }
    return out.empty() ? std::string("swiat") : out;
}

double distanceToSegment(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double len2 = glm::dot(ab, ab);
    const double t = len2 > 1e-12 ? std::clamp(glm::dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    return glm::length(p - (a + ab * t));
}

} // namespace

void WorldCreator::setAssetsDir(std::filesystem::path assets) {
    m_assets = std::move(assets);
    scanWorlds();
}

void WorldCreator::setStations(std::vector<LauncherStation> stations) {
    m_stations = std::move(stations);
    m_files.clear();
    m_views.clear();
}

void WorldCreator::scanWorlds() {
    m_worlds.clear();
    for (const std::filesystem::path& file : te::world::scanModFiles(m_assets / "mods" / "worlds", ".wld")) {
        std::string name = file.stem().string();
        if (auto w = te::world::loadWorldFile(file); w && !w.value().name.empty()) name = w.value().name;
        m_worlds.emplace_back(file.stem().string(), name);
    }
}

void WorldCreator::loadWorld(const std::string& stem) {
    auto w = te::world::loadWorldFile(m_assets / "mods" / "worlds" / (stem + ".wld"));
    if (!w) {
        m_message = w.error().message;
        return;
    }
    m_world = std::move(w).value();
    m_stem = stem;
    setText(m_name, m_world.name.empty() ? stem : m_world.name);
    m_pick = {};
    m_selectedTile = -1;
    m_dirty = false;
    m_message.clear();
    m_viewFitted = false;
    revalidate();
}

void WorldCreator::newWorld() {
    m_world = {};
    m_stem.clear();
    setText(m_name, "Nowy świat");
    m_pick = {};
    m_selectedTile = -1;
    m_places.clear();
    m_status.clear();
    m_valid = false;
    m_dirty = false;
}

bool WorldCreator::saveWorld() {
    m_world.name = m_name.data();
    if (m_stem.empty()) m_stem = fileStem(m_world.name);
    for (std::size_t i = 0; i < m_world.tiles.size() && i < m_places.size(); ++i) {
        m_world.tiles[i].place = m_places[i];
        m_world.tiles[i].autoPlace = false;
    }
    const auto r = te::world::saveWorldFile(m_assets / "mods" / "worlds" / (m_stem + ".wld"), m_world);
    if (!r) {
        m_message = r.error().message;
        return false;
    }
    m_dirty = false;
    m_message = std::format("Zapisano {}.wld.", m_stem);
    scanWorlds();
    return true;
}

te::world::StationFile* WorldCreator::station(const std::string& stem) {
    if (const auto it = m_files.find(stem); it != m_files.end()) return &it->second;
    const auto st = std::find_if(m_stations.begin(), m_stations.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    if (st == m_stations.end()) return nullptr;
    auto file = te::world::loadStationFile(st->file);
    if (!file) {
        m_message = file.error().message;
        return nullptr;
    }
    return &m_files.emplace(stem, std::move(file).value()).first->second;
}

const WorldCreator::TileView& WorldCreator::view(const std::string& stem) {
    if (const auto it = m_views.find(stem); it != m_views.end()) return it->second;
    TileView v;
    if (const te::world::StationFile* st = station(stem)) {
        for (const te::rail::TrackSegment& seg : st->net.segments()) {
            const double len = seg.curve.length();
            auto& line = v.lines.emplace_back();
            const int n = seg.curve.isStraight() ? 1 : std::max(2, static_cast<int>(len / 6.0));
            for (int i = 0; i <= n; ++i) line.push_back(xz(seg.curve.position(len * i / n)));
        }
    }
    return m_views.emplace(stem, std::move(v)).first->second;
}

void WorldCreator::addTile(const std::string& stem) {
    if (!station(stem)) return;
    te::world::WorldTile t;
    t.station = stem;
    t.place = {m_world.tiles.empty() ? 0.0 : m_center.x, m_world.tiles.empty() ? 0.0 : m_center.y, 0.0};
    m_world.tiles.push_back(t);
    m_selectedTile = static_cast<int>(m_world.tiles.size()) - 1;
    m_dirty = true;
    if (m_world.tiles.size() == 1) m_viewFitted = false;
    revalidate();
}

void WorldCreator::removeTile(std::size_t index) {
    m_world.tiles.erase(m_world.tiles.begin() + static_cast<std::ptrdiff_t>(index));
    if (index < m_places.size()) m_places.erase(m_places.begin() + static_cast<std::ptrdiff_t>(index));
    std::erase_if(m_world.links, [&](const te::world::WorldLink& l) { return l.tileA == index || l.tileB == index; });
    for (te::world::WorldLink& l : m_world.links) {
        if (l.tileA > index) --l.tileA;
        if (l.tileB > index) --l.tileB;
    }
    m_pick = {};
    m_selectedTile = -1;
    m_dirty = true;
    revalidate();
}

bool WorldCreator::linked(int tile, int connector) const {
    return std::any_of(m_world.links.begin(), m_world.links.end(), [&](const te::world::WorldLink& l) {
        return (static_cast<int>(l.tileA) == tile && static_cast<int>(l.connectorA) == connector) ||
               (static_cast<int>(l.tileB) == tile && static_cast<int>(l.connectorB) == connector);
    });
}

void WorldCreator::link(Pick a, Pick b) {
    if (a.tile == b.tile || linked(a.tile, a.connector) || linked(b.tile, b.connector)) return;
    auto hasLinks = [&](int t) {
        return std::any_of(m_world.links.begin(), m_world.links.end(),
                           [&](const te::world::WorldLink& l) { return static_cast<int>(l.tileA) == t || static_cast<int>(l.tileB) == t; });
    };
    Pick fixed = a, moved = b;
    if (hasLinks(b.tile) && !hasLinks(a.tile)) std::swap(fixed, moved);
    const bool snap = !hasLinks(moved.tile);
    te::world::StationFile* sf = station(m_world.tiles[static_cast<std::size_t>(fixed.tile)].station);
    te::world::StationFile* sm = station(m_world.tiles[static_cast<std::size_t>(moved.tile)].station);
    if (!sf || !sm) return;
    if (snap) {
        te::world::StationFile anchor = *sf;
        te::world::placeStation(anchor, m_places[static_cast<std::size_t>(fixed.tile)]);
        const auto p = te::world::snapPlacement(anchor, static_cast<std::size_t>(fixed.connector), *sm, static_cast<std::size_t>(moved.connector));
        if (!p) {
            m_message = p.error().message;
            return;
        }
        m_world.tiles[static_cast<std::size_t>(moved.tile)].place = p.value();
        m_world.tiles[static_cast<std::size_t>(moved.tile)].autoPlace = false;
        m_places[static_cast<std::size_t>(moved.tile)] = p.value();
    }
    m_world.links.push_back({static_cast<std::size_t>(a.tile), static_cast<std::size_t>(a.connector), static_cast<std::size_t>(b.tile),
                             static_cast<std::size_t>(b.connector)});
    m_dirty = true;
    revalidate();
}

bool WorldCreator::addConnectorAt(std::size_t tile, te::rail::EndRef end) {
    const std::string stem = m_world.tiles[tile].station;
    te::world::StationFile* sp = station(stem);
    if (!sp) return false;
    te::world::StationFile st = *sp;
    auto prepare = [&](te::rail::EndRef& e) -> std::string {
        const te::rail::TrackSegment& seg = st.net.segment(e.segment);
        const double len = seg.curve.length();
        const auto& c = seg.curve.controlPoints();
        const glm::dvec3 axis = glm::normalize(c[3] - c[0]);
        const double bend = std::max(glm::length(glm::cross(c[1] - c[0], axis)), glm::length(glm::cross(c[2] - c[0], axis)));
        if (!seg.curve.isStraight() && bend > 0.02) return "Koniec toru musi być prosty (50 m).";
        if (len < te::world::kConnectorLength - 0.01) return "Prosty koniec toru jest krótszy niż 50 m.";
        if (len > te::world::kConnectorLength + 0.01) {
            const bool finish = e.end == te::rail::End::Finish;
            const auto split = st.net.splitSegment(e.segment, finish ? len - te::world::kConnectorLength : te::world::kConnectorLength);
            e = finish ? te::rail::EndRef{split.second, te::rail::End::Finish} : te::rail::EndRef{split.first, te::rail::End::Start};
        }
        return {};
    };
    te::rail::EndRef a = end;
    const glm::dvec3 pa = st.net.endPosition(a);
    const glm::dvec3 da = te::rail::outwardDirection(st.net.segment(a.segment), a.end);
    te::rail::EndRef b{};
    for (const te::rail::EndRef& f : st.net.freeEnds()) {
        if (f == a) continue;
        const glm::dvec3 pf = st.net.endPosition(f);
        const glm::dvec3 df = te::rail::outwardDirection(st.net.segment(f.segment), f.end);
        const double d = glm::length(glm::dvec2(pf.x - pa.x, pf.z - pa.z));
        if (std::abs(d - te::world::kConnectorSpacing) < 0.3 && glm::dot(df, da) > 0.999) b = f;
    }
    if (std::string err = prepare(a); !err.empty()) {
        m_message = err;
        return false;
    }
    te::world::Connector c;
    c.name = std::format("Wyjazd_{}", st.connectors.size() + 1);
    c.tracks = 1;
    c.ends[0] = a;
    if (b.segment != te::rail::kInvalidId && prepare(b).empty()) {
        const glm::dvec3 right(-da.z, 0.0, da.x);
        const bool bRight = glm::dot(st.net.endPosition(b) - st.net.endPosition(a), right) > 0.0;
        c.tracks = 2;
        c.ends = bRight ? std::array<te::rail::EndRef, 2>{a, b} : std::array<te::rail::EndRef, 2>{b, a};
    }
    if (const std::string bad = te::world::validateConnector(st.net, c); !bad.empty()) {
        m_message = bad;
        return false;
    }
    st.connectors.push_back(c);
    const auto path = std::find_if(m_stations.begin(), m_stations.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    if (const auto r = te::world::saveStationFile(path->file, st); !r) {
        m_message = r.error().message;
        return false;
    }
    *sp = std::move(st);
    m_views.erase(stem);
    m_pick = {static_cast<int>(tile), static_cast<int>(sp->connectors.size()) - 1};
    setText(m_connectorName, displayName(c.name));
    m_message = std::format("Złącze ({} tor{}) dodane i zapisane w stacji.", c.tracks, c.tracks == 2 ? "y" : "");
    revalidate();
    return true;
}

void WorldCreator::revalidate() {
    m_places.resize(m_world.tiles.size());
    if (m_world.tiles.empty()) {
        m_status.clear();
        m_valid = false;
        return;
    }
    std::vector<te::world::StationFile> stations;
    for (const te::world::WorldTile& t : m_world.tiles) {
        const te::world::StationFile* st = station(t.station);
        if (!st) {
            m_status = "Brak stacji " + t.station + ".";
            m_valid = false;
            return;
        }
        stations.push_back(*st);
    }
    auto w = te::world::assembleWorld(m_world, std::move(stations));
    if (!w) {
        m_status = w.error().message;
        m_valid = false;
        for (std::size_t i = 0; i < m_world.tiles.size(); ++i) {
            if (!m_world.tiles[i].autoPlace) m_places[i] = m_world.tiles[i].place;
        }
        return;
    }
    m_places = w.value().places;
    const auto problems = w.value().net.validate();
    m_valid = problems.empty();
    const double km = w.value().net.totalLength() / 1000.0;
    m_status = m_valid ? std::format("Świat w porządku: {} kafli, {:.1f} km torów.", m_world.tiles.size(), km)
                       : std::format("Tory: {} uwag, np. {}", problems.size(), problems.front());
}

glm::dvec2 WorldCreator::toScreen(const glm::dvec2& p) const {
    return glm::dvec2(m_origin) + glm::dvec2(m_size) * 0.5 + (p - m_center) * m_scale;
}

glm::dvec2 WorldCreator::toWorld(const glm::dvec2& p) const {
    return m_center + (p - glm::dvec2(m_origin) - glm::dvec2(m_size) * 0.5) / m_scale;
}

void WorldCreator::fitView() {
    glm::dvec2 lo(1e18), hi(-1e18);
    for (std::size_t t = 0; t < m_world.tiles.size() && t < m_places.size(); ++t) {
        for (const auto& line : view(m_world.tiles[t].station).lines) {
            for (const glm::dvec2& p : line) {
                const glm::dvec2 w = xz(te::world::placePoint(m_places[t], {p.x, 0.0, p.y}));
                lo = glm::min(lo, w);
                hi = glm::max(hi, w);
            }
        }
    }
    if (lo.x > hi.x) {
        m_center = glm::dvec2(0.0);
        m_scale = 0.1;
    } else {
        m_center = (lo + hi) * 0.5;
        const glm::dvec2 ext = glm::max(hi - lo, glm::dvec2(200.0));
        m_scale = std::min((m_size.x - 80.0) / ext.x, (m_size.y - 80.0) / ext.y);
    }
    m_viewFitted = true;
}

void WorldCreator::drawPanel(float width, float height, std::optional<std::string>& drive) {
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24.f, 24.f});
    if (ImGui::Begin("##world_panel", nullptr, kFlags)) {
        const float inner = width - 48.f;
        ui::display("Kreator świata", 44.f, ui::kSignWhite);
        ImGui::BeginChild("##world_scroll", {0.f, -160.f}, ImGuiChildFlags_None);
        const float cw = ImGui::GetContentRegionAvail().x - 2.f;
        ui::heading("Światy");
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
        for (const auto& [stem, name] : m_worlds) {
            ImGui::PushID(stem.c_str());
            if (ui::menuRow(name.c_str(), nullptr, cw, ui::RowStyle::Panel, true, stem == m_stem) && stem != m_stem) loadWorld(stem);
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        ImGui::Dummy({0.f, 6.f});
        if (ui::textLink("Nowy świat")) newWorld();

        ui::heading("Nazwa");
        ImGui::SetNextItemWidth(cw);
        if (ImGui::InputText("##name", m_name.data(), m_name.size())) m_dirty = true;

        ui::heading("Kafle");
        for (std::size_t i = 0; i < m_world.tiles.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const bool sel = static_cast<int>(i) == m_selectedTile;
            ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + cw, p.y + 38.f}, sel ? IM_COL32(244, 244, 239, 30) : IM_COL32(244, 244, 239, 10));
            if (sel) ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + 4.f, p.y + 38.f}, ui::kPoster);
            if (ImGui::InvisibleButton("##sel", {cw - 40.f, 38.f})) m_selectedTile = static_cast<int>(i);
            const te::world::StationFile* st = station(m_world.tiles[i].station);
            ImGui::GetWindowDrawList()->AddText(ui::displayFont(), 22.f, {p.x + 14.f, p.y + 7.f}, ui::kSignWhite,
                                                st ? displayName(st->name).c_str() : m_world.tiles[i].station.c_str());
            ImGui::SetCursorScreenPos({p.x + cw - 34.f, p.y + 4.f});
            const bool remove = ui::chip("##del", "×");
            ImGui::SetCursorScreenPos({p.x, p.y + 42.f});
            ImGui::Dummy({0.f, 0.f});
            ImGui::PopID();
            if (remove) {
                removeTile(i);
                break;
            }
        }
        if (m_selectedTile >= 0 && m_selectedTile < static_cast<int>(m_world.tiles.size())) {
            const float q = (cw - 24.f) / 4.f;
            const double steps[] = {-15.0, -1.0, 1.0, 15.0};
            const char* labels[] = {"-15°", "-1°", "+1°", "+15°"};
            for (int k = 0; k < 4; ++k) {
                if (k) ImGui::SameLine(0.f, 8.f);
                if (ui::tile(labels[k], q, 36.f)) {
                    te::world::WorldTile& t = m_world.tiles[static_cast<std::size_t>(m_selectedTile)];
                    t.place = m_places[static_cast<std::size_t>(m_selectedTile)];
                    t.place.yawDeg += steps[k];
                    t.autoPlace = false;
                    m_dirty = true;
                    revalidate();
                }
            }
        }
        ui::heading("Dodaj stację");
        const float half = (cw - 8.f) * 0.5f;
        for (std::size_t i = 0; i < m_stations.size(); ++i) {
            if (i % 2) ImGui::SameLine(0.f, 8.f);
            ImGui::PushID(static_cast<int>(i));
            if (ui::tile(m_stations[i].name.c_str(), half, 40.f)) addTile(m_stations[i].stem);
            ImGui::PopID();
        }

        ui::heading("Połączenia");
        if (m_world.links.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextUnformatted("Brak.");
            ImGui::PopStyleColor();
        }
        for (std::size_t i = 0; i < m_world.links.size(); ++i) {
            const te::world::WorldLink& l = m_world.links[i];
            auto label = [&](std::size_t tile, std::size_t c) {
                const te::world::StationFile* st = tile < m_world.tiles.size() ? station(m_world.tiles[tile].station) : nullptr;
                if (!st || c >= st->connectors.size()) return std::string("?");
                return displayName(st->name) + ": " + displayName(st->connectors[c].name);
            };
            ImGui::PushID(static_cast<int>(i) + 1000);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw - 44.f);
            ImGui::TextUnformatted((label(l.tileA, l.connectorA) + "  ↔  " + label(l.tileB, l.connectorB)).c_str());
            ImGui::PopTextWrapPos();
            const ImVec2 after = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos({p.x + cw - 32.f, p.y});
            const bool remove = ui::chip("##unlink", "×", 26.f);
            ImGui::SetCursorScreenPos({after.x, std::max(after.y, p.y + 30.f) + 4.f});
            ImGui::Dummy({0.f, 0.f});
            ImGui::PopID();
            if (remove) {
                m_world.links.erase(m_world.links.begin() + static_cast<std::ptrdiff_t>(i));
                m_dirty = true;
                revalidate();
                break;
            }
        }
        if (m_pick.tile >= 0 && m_pick.tile < static_cast<int>(m_world.tiles.size())) {
            te::world::StationFile* st = station(m_world.tiles[static_cast<std::size_t>(m_pick.tile)].station);
            if (st && m_pick.connector < static_cast<int>(st->connectors.size())) {
                ui::heading("Złącze");
                ImGui::SetNextItemWidth(cw);
                ImGui::InputText("##conn", m_connectorName.data(), m_connectorName.size());
                ImGui::Dummy({0.f, 4.f});
                if (ui::tile("Zapisz nazwę w stacji", cw, 40.f)) {
                    std::string name = m_connectorName.data();
                    std::replace(name.begin(), name.end(), ' ', '_');
                    if (!name.empty()) {
                        st->connectors[static_cast<std::size_t>(m_pick.connector)].name = name;
                        const auto path = std::find_if(m_stations.begin(), m_stations.end(),
                                                       [&](const LauncherStation& s) { return s.stem == m_world.tiles[static_cast<std::size_t>(m_pick.tile)].station; });
                        const auto r = te::world::saveStationFile(path->file, *st);
                        m_message = r ? std::string("Nazwa złącza zapisana w stacji.") : r.error().message;
                    }
                }
            }
        }
        ImGui::EndChild();

        ImGui::Dummy({0.f, 4.f});
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
        ImGui::PushStyleColor(ImGuiCol_Text, m_valid ? kLinked : ui::kSignal);
        if (!m_status.empty()) ImGui::TextUnformatted(m_status.c_str());
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
        if (!m_message.empty()) ImGui::TextUnformatted(m_message.c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPosY(height - 24.f - 58.f - 34.f);
        if (ui::bigButton(m_dirty ? "Zapisz *" : "Zapisz", {inner, 58.f}, !m_world.tiles.empty())) saveWorld();
        ImGui::Dummy({0.f, 8.f});
        if (m_valid && ui::textLink("Jedź po świecie") && saveWorld()) drive = m_stem;
        if (m_valid) ImGui::SameLine(0.f, 28.f);
        if (ui::textLink("Zamknij")) m_open = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void WorldCreator::drawMap(float x, float width, float height) {
    ImGui::SetNextWindowPos({x, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kMapBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    if (ImGui::Begin("##world_map", nullptr, kFlags | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar)) {
        const ImVec2 o = ImGui::GetCursorScreenPos();
        m_origin = {o.x, o.y};
        m_size = {width, height};
        if (!m_viewFitted) fitView();
        ImGui::InvisibleButton("##canvas", {width, height}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const glm::dvec2 mouse{io.MousePos.x, io.MousePos.y};
        if (hovered && io.MouseWheel != 0.f) {
            const glm::dvec2 before = toWorld(mouse);
            m_scale = std::clamp(m_scale * std::pow(1.2, io.MouseWheel), 0.005, 20.0);
            m_center += before - toWorld(mouse);
        }
        if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) m_center -= glm::dvec2(io.MouseDelta.x, io.MouseDelta.y) / m_scale;

        struct Hit {
            int tile = -1, connector = -1;
            te::rail::EndRef end{};
            double d = 1e9;
        };
        Hit nearConn, nearEnd, nearTrack;
        for (std::size_t t = 0; t < m_world.tiles.size() && t < m_places.size(); ++t) {
            const te::world::Placement& pl = m_places[t];
            const bool sel = static_cast<int>(t) == m_selectedTile;
            const ImU32 col = sel ? ui::kPoster : kTrack;
            for (const auto& line : view(m_world.tiles[t].station).lines) {
                for (std::size_t i = 1; i < line.size(); ++i) {
                    const glm::dvec2 a = toScreen(xz(te::world::placePoint(pl, {line[i - 1].x, 0.0, line[i - 1].y})));
                    const glm::dvec2 b = toScreen(xz(te::world::placePoint(pl, {line[i].x, 0.0, line[i].y})));
                    dl->AddLine({static_cast<float>(a.x), static_cast<float>(a.y)}, {static_cast<float>(b.x), static_cast<float>(b.y)}, col, sel ? 2.f : 1.4f);
                    if (hovered) {
                        const double d = distanceToSegment(mouse, a, b);
                        if (d < 7.0 && d < nearTrack.d) nearTrack = {static_cast<int>(t), -1, {}, d};
                    }
                }
            }
            const te::world::StationFile* st = station(m_world.tiles[t].station);
            if (!st) continue;
            std::vector<te::rail::EndRef> connectorEnds;
            for (std::size_t c = 0; c < st->connectors.size(); ++c) {
                const te::world::Connector& cn = st->connectors[c];
                glm::dvec3 mid(0.0);
                for (int k = 0; k < cn.tracks; ++k) {
                    connectorEnds.push_back(cn.ends[static_cast<std::size_t>(k)]);
                    mid += st->net.endPosition(cn.ends[static_cast<std::size_t>(k)]);
                }
                mid /= static_cast<double>(cn.tracks);
                const glm::dvec2 s = toScreen(xz(te::world::placePoint(pl, mid)));
                const bool isLinked = linked(static_cast<int>(t), static_cast<int>(c));
                const bool picked = m_pick.tile == static_cast<int>(t) && m_pick.connector == static_cast<int>(c);
                const ImVec2 sp{static_cast<float>(s.x), static_cast<float>(s.y)};
                dl->AddCircleFilled(sp, 7.f, isLinked ? kLinked : ui::kPoster);
                if (picked) dl->AddCircle(sp, 12.f, ui::kSignWhite, 0, 2.5f);
                if ((isLinked ? m_scale > 0.3 : m_scale > 0.04) || picked) {
                    const std::string name = displayName(cn.name);
                    dl->AddText(ui::displayFont(), 16.f, {sp.x + 10.f, sp.y - 8.f}, isLinked ? kLinked : ui::kSignWhite, name.c_str());
                }
                if (hovered) {
                    const double d = glm::length(mouse - s);
                    if (d < 12.0 && d < nearConn.d) nearConn = {static_cast<int>(t), static_cast<int>(c), {}, d};
                }
            }
            if (hovered && m_scale > 0.05) {
                for (const te::rail::EndRef& e : st->net.freeEnds()) {
                    if (std::find(connectorEnds.begin(), connectorEnds.end(), e) != connectorEnds.end()) continue;
                    if (st->net.segment(e.segment).bufferStop[static_cast<std::size_t>(e.end)]) continue;
                    const glm::dvec2 s = toScreen(xz(te::world::placePoint(pl, st->net.endPosition(e))));
                    const double d = glm::length(mouse - s);
                    if (d < 9.0 && d < nearEnd.d) nearEnd = {static_cast<int>(t), -1, e, d};
                }
            }
        }
        if (nearConn.tile < 0 && nearEnd.tile >= 0) {
            const te::world::StationFile* st = station(m_world.tiles[static_cast<std::size_t>(nearEnd.tile)].station);
            const glm::dvec2 s = toScreen(xz(te::world::placePoint(m_places[static_cast<std::size_t>(nearEnd.tile)], st->net.endPosition(nearEnd.end))));
            dl->AddCircle({static_cast<float>(s.x), static_cast<float>(s.y)}, 9.f, ui::kSignWhite, 0, 2.f);
        }
        if (nearConn.tile >= 0 || nearEnd.tile >= 0 || nearTrack.tile >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (nearConn.tile >= 0) {
                const Pick hit{nearConn.tile, nearConn.connector};
                if (m_pick.tile >= 0 && m_pick.tile != hit.tile && !linked(hit.tile, hit.connector) && !linked(m_pick.tile, m_pick.connector)) {
                    link(m_pick, hit);
                    m_pick = {};
                } else {
                    m_pick = hit;
                    const te::world::StationFile* st = station(m_world.tiles[static_cast<std::size_t>(hit.tile)].station);
                    if (st) setText(m_connectorName, displayName(st->connectors[static_cast<std::size_t>(hit.connector)].name));
                }
            } else if (nearEnd.tile >= 0) {
                addConnectorAt(static_cast<std::size_t>(nearEnd.tile), nearEnd.end);
            } else if (nearTrack.tile >= 0) {
                m_selectedTile = nearTrack.tile;
                m_dragging = true;
                m_dragStart = toWorld(mouse);
                m_dragPlace = m_places[static_cast<std::size_t>(nearTrack.tile)];
            } else {
                m_pick = {};
                m_selectedTile = -1;
            }
        }
        if (m_dragging) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const glm::dvec2 d = toWorld(mouse) - m_dragStart;
                te::world::Placement p = m_dragPlace;
                p.x += d.x;
                p.z += d.y;
                if (m_selectedTile >= 0 && glm::length(d) > 0.0) m_places[static_cast<std::size_t>(m_selectedTile)] = p;
            } else {
                m_dragging = false;
                if (m_selectedTile >= 0) {
                    te::world::WorldTile& t = m_world.tiles[static_cast<std::size_t>(m_selectedTile)];
                    const te::world::Placement& p = m_places[static_cast<std::size_t>(m_selectedTile)];
                    if (p.x != t.place.x || p.z != t.place.z || t.autoPlace) {
                        t.place = p;
                        t.autoPlace = false;
                        m_dirty = true;
                        revalidate();
                    }
                }
            }
        }
        ImGui::SetCursorScreenPos({o.x + 20.f, o.y + height - 62.f});
        if (ui::tile("Cały świat", 150.f, 44.f)) fitView();
        double barM = std::pow(10.0, std::floor(std::log10(150.0 / m_scale)));
        if (barM * 5.0 * m_scale <= 160.0) barM *= 5.0;
        else if (barM * 2.0 * m_scale <= 160.0) barM *= 2.0;
        const float barPx = static_cast<float>(barM * m_scale);
        const ImVec2 b0{o.x + width - barPx - 30.f, o.y + height - 30.f};
        dl->AddLine(b0, {b0.x + barPx, b0.y}, ui::kSignWhite, 2.f);
        const std::string barText = barM >= 1000.0 ? std::format("{:.0f} km", barM / 1000.0) : std::format("{:.0f} m", barM);
        dl->AddText({b0.x, b0.y - 18.f}, ui::kSignWhite, barText.c_str());
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

std::optional<std::string> WorldCreator::draw() {
    if (!m_open) return std::nullopt;
    std::optional<std::string> drive;
    if (m_name[0] == '\0' && m_world.tiles.empty()) setText(m_name, "Nowy świat");
    if (!m_autoLoaded) {
        m_autoLoaded = true;
        if (m_stem.empty() && m_world.tiles.empty() && !m_worlds.empty()) loadWorld(m_worlds.front().first);
    }
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float panel = std::clamp(screen.x * 0.27f, 380.f, 480.f);
    drawPanel(panel, screen.y, drive);
    drawMap(panel, screen.x - panel, screen.y);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput) {
        if (m_pick.tile >= 0) m_pick = {};
        else m_open = false;
    }
    if (drive) m_open = false;
    return drive;
}

} // namespace game
