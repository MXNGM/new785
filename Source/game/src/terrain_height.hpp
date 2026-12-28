#pragma once

// Height of the ground under (x, z) for the station being shown (te::world::Terrain of the .stn, 0 without one).
// Set on the main thread before the scenery is rebuilt; the chunk builders only read.

#include "te/world/terrain.hpp"

#include <atomic>
#include <memory>
#include <vector>

namespace game {

namespace terrain_detail {
inline std::atomic<const te::world::Terrain*>& slot() {
    static std::atomic<const te::world::Terrain*> s{nullptr};
    return s;
}
inline std::vector<std::unique_ptr<te::world::Terrain>>& keep() {
    static std::vector<std::unique_ptr<te::world::Terrain>> k;
    return k;
}
} // namespace terrain_detail

inline void setTerrain(const te::world::Terrain& t) {
    auto copy = std::make_unique<te::world::Terrain>(t);
    const te::world::Terrain* raw = copy->empty() ? nullptr : copy.get();
    terrain_detail::keep().push_back(std::move(copy));
    terrain_detail::slot().store(raw);
}

[[nodiscard]] inline const te::world::Terrain* terrainOrNull() { return terrain_detail::slot().load(); }

[[nodiscard]] inline double terrainY(double x, double z) {
    const te::world::Terrain* t = terrain_detail::slot().load();
    return t ? t->atFar(x, z, 0.04) : 0.0;
}

} // namespace game
