#include "map_loader.hpp"

#include "te/core/clock.hpp"
#include "te/core/log.hpp"
#include "te/rail/supported_gauges.hpp"
#include "te/world/station_file.hpp"

#include <format>
#include <future>

namespace game {

namespace {

void append(te::world::Scenery& all, te::world::Scenery&& s) {
    auto move = [](auto& to, auto& from) {
        to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
        from.clear();
    };
    move(all.ground, s.ground);
    move(all.roads, s.roads);
    move(all.buildings, s.buildings);
    move(all.trees, s.trees);
    move(all.fences, s.fences);
    move(all.zones, s.zones);
    move(all.props, s.props);
    move(all.paint, s.paint);
}

bool loadWorld(LoadedMap& out, const std::string& stem, const std::map<std::string, std::filesystem::path>& stationFiles,
               const std::map<std::string, std::filesystem::path>& worldFiles) {
    const auto file = worldFiles.find(stem);
    if (file == worldFiles.end()) {
        out.error = "unknown world: " + stem;
        return false;
    }
    auto world = te::world::loadWorldFile(file->second);
    if (!world) {
        out.error = world.error().message;
        return false;
    }
    std::vector<std::future<te::Result<te::world::StationFile>>> jobs;
    for (const te::world::WorldTile& t : world.value().tiles) {
        const auto path = stationFiles.find(t.station);
        if (path == stationFiles.end()) {
            out.error = std::format("world {}: no station {}", stem, t.station);
            return false;
        }
        jobs.push_back(std::async(std::launch::async, [p = path->second] { return te::world::loadStationFile(p); }));
    }
    std::vector<te::world::StationFile> stations;
    for (auto& job : jobs) {
        auto st = job.get();
        if (!st) {
            out.error = st.error().message;
            return false;
        }
        stations.push_back(std::move(st).value());
    }
    auto assembled = te::world::assembleWorld(world.value(), std::move(stations));
    if (!assembled) {
        out.error = std::format("world {}: {}", stem, assembled.error().message);
        return false;
    }
    te::world::AssembledWorld& aw = assembled.value();
    out.world = true;
    out.name = world.value().name.empty() ? stem : world.value().name;
    out.net = std::move(aw.net);
    out.start = aw.start;
    out.platforms = std::move(aw.platforms);
    out.connectors = std::move(aw.openConnectors);
    out.tiles = std::move(aw.tiles);
    out.full = std::make_shared<te::world::Scenery>();
    for (te::world::WorldTileData& t : out.tiles) append(*out.full, std::move(t.scenery));
    return true;
}

bool loadStation(LoadedMap& out, const std::string& name, const std::map<std::string, std::filesystem::path>& stationFiles) {
    auto it = stationFiles.find(name);
    if (it == stationFiles.end()) {
        for (auto i = stationFiles.begin(); i != stationFiles.end(); ++i) {
            if (i->first.rfind(name, 0) == 0) {
                it = i;
                break;
            }
        }
    }
    if (it == stationFiles.end()) {
        out.error = "unknown station: " + name;
        return false;
    }
    auto st = te::world::loadStationFile(it->second);
    if (!st) {
        out.error = st.error().message;
        return false;
    }
    if (const auto bad = te::rail::firstUnsupportedGauge(st.value().net)) {
        out.error = std::format("station {}: gauge {:.0f} mm not supported (only 1435 mm)", st.value().name, *bad * 1000.0);
        return false;
    }
    out.stem = it->first;
    out.stationPath = it->second;
    out.name = st.value().name;
    out.net = std::move(st.value().net);
    out.start = st.value().start;
    out.platforms = std::move(st.value().platforms);
    out.connectors = std::move(st.value().connectors);
    out.full = std::make_shared<te::world::Scenery>(std::move(st.value().scenery));
    return true;
}

} // namespace

std::shared_ptr<LoadedMap> loadMap(const te::world::Scenario& scenario, const std::map<std::string, std::filesystem::path>& stationFiles,
                                   const std::map<std::string, std::filesystem::path>& worldFiles, std::atomic<float>* progress) {
    auto step = [&](float v) {
        if (progress) *progress = v;
    };
    auto out = std::make_shared<LoadedMap>();
    step(0.05f);
    const double t0 = te::nowSeconds();
    out->stem = scenario.world.empty() ? scenario.station : scenario.world;
    const bool ok = scenario.world.empty() ? loadStation(*out, scenario.station, stationFiles) : loadWorld(*out, scenario.world, stationFiles, worldFiles);
    if (!ok) return out;
    step(0.3f);
    const double t1 = te::nowSeconds();
    out->validation = out->net.validate();
    te::world::Scenery& full = *out->full;
    out->props = full.props;
    out->vegetation = std::make_shared<VegetationField>();
    out->vegetation->build(full, out->net, out->platforms, out->connectors);
    const double t2 = te::nowSeconds();
    step(0.45f);
    out->store = std::make_shared<ChunkStore>();
    out->store->add(full);
    out->store->addTrack(out->net);
    out->store->finish();
    out->treePositions.reserve(full.trees.size());
    for (const te::world::Tree& t : full.trees) out->treePositions.emplace_back(t.x, t.z);
    for (const te::world::VegetationZone& z : full.zones) {
        for (const te::world::Point2& p : z.points) out->treePositions.emplace_back(p.x, p.z);
    }
    step(0.5f);
    TE_LOG_INFO("app", "map {}: file {:.0f} ms, vegetation {:.0f} ms, chunks {:.0f} ms ({} chunks)", out->stem, (t1 - t0) * 1000.0,
                (t2 - t1) * 1000.0, (te::nowSeconds() - t2) * 1000.0, out->store->chunks.size());
    return out;
}

} // namespace game
