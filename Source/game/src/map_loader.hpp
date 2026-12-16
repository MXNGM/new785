#pragma once

#include "vegetation.hpp"
#include "world_stream.hpp"

#include "te/rail/track_network.hpp"
#include "te/world/connector.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenario_file.hpp"
#include "te/world/scenery.hpp"
#include "te/world/world_file.hpp"

#include <glm/vec2.hpp>

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace game {

struct LoadedMap {
    std::string error;
    bool world = false;
    std::string stem, name;
    std::filesystem::path stationPath;
    te::rail::TrackNetwork net;
    te::rail::TrackPosition start{};
    std::vector<te::world::PlatformPiece> platforms;
    std::vector<te::world::WorldTileData> tiles;
    std::vector<te::world::Connector> connectors;
    std::vector<te::world::Prop> props;
    std::shared_ptr<te::world::Scenery> full;
    std::shared_ptr<ChunkStore> store;
    std::shared_ptr<VegetationField> vegetation;
    std::vector<glm::dvec2> treePositions;
    std::vector<std::string> validation;
};

[[nodiscard]] std::shared_ptr<LoadedMap> loadMap(const te::world::Scenario& scenario,
                                                 const std::map<std::string, std::filesystem::path>& stationFiles,
                                                 const std::map<std::string, std::filesystem::path>& worldFiles,
                                                 std::atomic<float>* progress = nullptr);

} // namespace game
