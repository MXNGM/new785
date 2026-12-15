#pragma once

// World creator (T5) of 785editor: station tiles on one map, joined connector to connector (TD2 style). Click an
// open connector, then one of another tile: the second tile snaps to the first. Drag a tile to move it, turn it from
// the panel. A free track end without a connector becomes one on click (its last 50 m must be straight); connectors
// are named here and saved into the station file. The world is reassembled after every change to show problems.

#include "launcher.hpp"

#include "te/world/station_file.hpp"
#include "te/world/world_file.hpp"

#include <glm/vec2.hpp>
#include <imgui.h>

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace game {

class WorldCreator {
public:
    void setAssetsDir(std::filesystem::path assets);
    void setStations(std::vector<LauncherStation> stations);
    void open() { m_open = true; }
    [[nodiscard]] bool isOpen() const noexcept { return m_open; }
    // Draws while open. Returns a world stem to drive on (saved first), once.
    std::optional<std::string> draw();

private:
    struct TileView {
        std::vector<std::vector<glm::dvec2>> lines; // local track polylines
    };
    struct Pick {
        int tile = -1;
        int connector = -1;
    };

    void scanWorlds();
    void loadWorld(const std::string& stem);
    void newWorld();
    bool saveWorld();
    te::world::StationFile* station(const std::string& stem);
    const TileView& view(const std::string& stem);
    void addTile(const std::string& stem);
    void removeTile(std::size_t index);
    void link(Pick a, Pick b);
    bool addConnectorAt(std::size_t tile, te::rail::EndRef end);
    void revalidate();
    [[nodiscard]] bool linked(int tile, int connector) const;
    [[nodiscard]] glm::dvec2 toScreen(const glm::dvec2& p) const;
    [[nodiscard]] glm::dvec2 toWorld(const glm::dvec2& p) const;
    void fitView();
    void drawPanel(float width, float height, std::optional<std::string>& drive);
    void drawMap(float x, float width, float height);

    std::filesystem::path m_assets;
    bool m_open = false;
    std::vector<LauncherStation> m_stations;
    std::map<std::string, te::world::StationFile> m_files;
    std::map<std::string, TileView> m_views;
    std::vector<std::pair<std::string, std::string>> m_worlds; // stem, name
    std::string m_stem;
    std::array<char, 64> m_name{};
    te::world::World m_world;
    std::vector<te::world::Placement> m_places; // resolved
    bool m_dirty = false;
    std::string m_status;
    bool m_valid = false;
    std::string m_message;
    Pick m_pick;
    int m_selectedTile = -1;
    std::array<char, 64> m_connectorName{};
    bool m_dragging = false;
    glm::dvec2 m_dragStart{0.0};
    te::world::Placement m_dragPlace;
    bool m_viewFitted = false;
    bool m_autoLoaded = false;
    glm::dvec2 m_center{0.0};
    double m_scale = 0.1;
    glm::vec2 m_origin{0.f}, m_size{1.f};
};

} // namespace game
