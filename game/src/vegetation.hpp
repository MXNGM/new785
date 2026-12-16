#pragma once

// Trees of vegetation zones (te::world::VegetationZone): one candidate per cell of a world grid sized by
// the density, jittered by a hash of the cell, so a zone looks random but is the same on every load.
// Candidates keep clear of tracks, platforms, roads and buildings, stay on the station ground and belong
// to the last zone that contains them (density 0 = clearing).

#include "te/rail/track_network.hpp"
#include "te/world/connector.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenery.hpp"

#include <memory>
#include <span>
#include <vector>

namespace game {

[[nodiscard]] std::vector<te::world::Tree> zoneTrees(std::span<const te::world::VegetationZone> zones,
                                                     const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                                                     std::span<const te::world::PlatformPiece> platforms,
                                                     std::span<const te::world::Connector> connectors = {});
// Small pack bushes (variant 2) on open land (zones up to 50 per ha), 20x the zone density.
[[nodiscard]] std::vector<te::world::Tree> zoneBushes(std::span<const te::world::VegetationZone> zones, const te::world::Scenery& scenery,
                                                      const te::rail::TrackNetwork& track,
                                                      std::span<const te::world::PlatformPiece> platforms,
                                                      std::span<const te::world::Connector> connectors = {});
struct VegetationObstacles;

// Grass tufts (variant kGrassVariant) over the station ground's bounds, up to the ballast edge. A station has
// a million of them, so only the ones near the camera are made (same places on every query).
class VegetationField {
public:
    VegetationField();
    ~VegetationField();
    VegetationField(const VegetationField&) = delete;
    VegetationField& operator=(const VegetationField&) = delete;
    void build(const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
               std::span<const te::world::PlatformPiece> platforms, std::span<const te::world::Connector> connectors = {});
    void trees(double x0, double z0, double x1, double z1, std::vector<te::world::Tree>& out) const;
    void grass(double x, double z, double radius, std::vector<te::world::Tree>& out) const;

private:
    struct Data;
    std::shared_ptr<Data> m_data;
};

class GrassField {
public:
    GrassField();
    ~GrassField();
    GrassField(const GrassField&) = delete;
    GrassField& operator=(const GrassField&) = delete;
    void build(const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
               std::span<const te::world::PlatformPiece> platforms, std::span<const te::world::Connector> connectors = {});
    // Tufts within `radius` of (x, z); `out` is cleared and reused.
    void query(double x, double z, double radius, std::vector<te::world::Tree>& out) const;
    void use(std::shared_ptr<const VegetationField> field);

private:
    std::unique_ptr<VegetationObstacles> m_obs;
    std::shared_ptr<const VegetationField> m_field;
};

} // namespace game
