#pragma once

// "New station from OSM" window of 785editor (M5.6): load an OSM extract (assets/osm/*.json.gz), draw the
// station polygon on the map, generate (te::osm::generateStation) and write mods/stations/<name>.stn.
// Regeneration keeps manual edits: the last generator output is kept as <name>.stn.gen and merged
// (te/osm/station_merge.hpp).

#include "map_tiles.hpp"

#include "te/osm/osm_data.hpp"

#include <glm/vec2.hpp>
#include <imgui.h>

#include <array>
#include <atomic>
#include <future>
#include <mutex>
#include <thread>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace game {

class GeneratorPanel {
public:
    GeneratorPanel() = default;
    ~GeneratorPanel();
    GeneratorPanel(const GeneratorPanel&) = delete;
    GeneratorPanel& operator=(const GeneratorPanel&) = delete;
    void setAssetsDir(std::filesystem::path assets);
    // Draws the window while open. Returns the written .stn to load, once.
    std::optional<std::filesystem::path> draw();
    void open() { m_open = true; }
    [[nodiscard]] bool isOpen() const noexcept { return m_open; }

    // Headless (tests, --generate): polygon file + data files -> .stn, with the merge. Returns a message.
    struct Outcome {
        bool ok = false;
        std::filesystem::path stn;
        std::string message;
    };
    [[nodiscard]] Outcome generate(const std::filesystem::path& stationsDir, const te::osm::PolygonFile& polygon,
                                   const te::osm::OsmData& data) const;

private:
    void scanData();
    void loadData(te::usize index);
    void loadPolygonFile(const std::filesystem::path& path);
    void loadNeighbors(const std::string& ownStem);
    [[nodiscard]] glm::dvec2 snapToNeighbors(glm::dvec2 p, double radius) const;
    void drawMap();
    struct ExitPoint {
        glm::dvec2 p{0.0};    // map coordinates
        std::string name;     // given by the user ("" = auto)
        std::string autoName; // from the generator
        int tracks = 1;
    };
    [[nodiscard]] std::vector<std::pair<double, double>> ringLonLat() const;
    [[nodiscard]] bool dataCovers() const;
    [[nodiscard]] std::string stationName() const;
    void startFetch();
    void startPbfRead();
    void saveSource() const;
    void loadSource();
    void pollFetch(std::optional<std::filesystem::path>& result);
    void pollPreview();
    void runGenerate(std::optional<std::filesystem::path>& result);
    void finishGenerate(const Outcome& r, const te::osm::PolygonFile& pf, std::optional<std::filesystem::path>& result);
    void drawTiles(ImDrawList* dl, glm::dvec2 vlo, glm::dvec2 vhi, const std::function<ImVec2(glm::dvec2)>& toScreen);
    [[nodiscard]] glm::dvec2 toLocal(double lat, double lon) const;
    [[nodiscard]] std::pair<double, double> toLonLat(glm::dvec2 p) const;

    std::filesystem::path m_assets;
    bool m_open = false;
    std::vector<std::filesystem::path> m_dataFiles; // *.json.gz without *_barriers
    int m_selected = -1;
    te::osm::OsmData m_data;
    std::string m_loadedStem;
    double m_lat0 = 0.0, m_lon0 = 0.0, m_kx = 1.0;

    struct Line {
        glm::dvec2 lo, hi;
        std::vector<glm::dvec2> pts;
        unsigned color;
        float width;
        bool closed;
    };
    std::vector<Line> m_lines;
    struct Label {
        glm::dvec2 p;
        std::string text;
    };
    std::vector<Label> m_labels;
    struct Marker {
        glm::dvec2 p;
        std::string text; // track number; empty for a buffer stop
        bool buffer = false;
    };
    std::vector<Marker> m_markers;
    struct Neighbor {
        std::string name;
        std::vector<std::pair<double, double>> lonLat;
        std::vector<glm::dvec2> pts;
    };
    std::vector<Neighbor> m_neighbors;

    glm::dvec2 m_center{0.0};
    double m_scale = 0.5; // pixels per metre
    std::vector<glm::dvec2> m_polygon;   // local metres
    std::array<char, 96> m_name{};
    std::array<char, 16> m_startTrack{'1'};
    double m_newLat = 50.32, m_newLon = 19.13, m_newHalf = 1500.0; // area for a new Overpass query
    std::string m_message;
    std::string m_query;
    std::unique_ptr<MapTiles> m_tiles;
    double m_dataW = 0.0, m_dataE = 0.0, m_dataS = 0.0, m_dataN = 0.0;
    std::vector<ExitPoint> m_exits;
    int m_selectedExit = -1;
    std::array<char, 64> m_exitName{};
    std::future<std::vector<ExitPoint>> m_previewJob;
    mutable std::atomic<int> m_genStage{0};
    mutable std::atomic<float> m_genTarget{0.f};
    float m_genShown = 0.f;
    std::future<Outcome> m_genJob; // generation (heights download, generator, merge) off the UI thread
    te::osm::PolygonFile m_genPolygon;
    std::chrono::steady_clock::time_point m_genStart;
    std::size_t m_previewHash = 0;
    double m_previewDue = -1.0;
    int m_runPending = 0;
    std::thread m_fetch;
    std::atomic<int> m_fetchState{0}; // 0 idle, 1 downloading, 2 done, 3 failed
    std::atomic<long long> m_fetchBytes{0};
    std::mutex m_fetchMutex;
    std::string m_fetchError;
    std::filesystem::path m_fetchPath;
    int m_source = 1; // 0 PBF file, 1 Overpass
    std::string m_pbfPath;
    std::atomic<float> m_fetchProgress{0.f};
    bool m_generateAfterFetch = false;
    bool m_downloadTerrain = false; // fetch heights (NMT, ~2 MB) when not cached; off by default: the owner saves internet
    bool m_pbfDialog = false; // internet sources failed: ask for an .osm.pbf file
    int m_background = 1; // 0 none, 1 map
    bool m_showLines = true;
    glm::dvec2 m_viewLo{0.0}, m_viewHi{0.0};
};

} // namespace game
