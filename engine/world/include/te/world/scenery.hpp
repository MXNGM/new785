#pragma once

// Static station scenery from the generator (M5): grass, roads, buildings, trees. Flat terrain (y = 0).
// Data only; game/src turns it into meshes and instance sets.

#include "te/core/types.hpp"

#include <span>
#include <vector>

namespace te::world {

inline constexpr int kTreeVariants = 3;

struct Point2 {
    double x = 0, z = 0;
};

struct GroundPolygon {
    std::vector<Point2> points;
};

struct Road {
    double width = 6.0;
    std::vector<Point2> points;
};

struct Building {
    double height = 9.0;
    std::vector<Point2> points;
};

struct Tree {
    double x = 0, z = 0;
    u8 variant = 0;
};

struct Scenery {
    std::vector<GroundPolygon> ground;
    std::vector<Road> roads;
    std::vector<Building> buildings;
    std::vector<Tree> trees;
    [[nodiscard]] bool empty() const noexcept { return ground.empty() && roads.empty() && buildings.empty() && trees.empty(); }
};

// Signed area in (x, z): sum of x_i * z_(i+1) - x_(i+1) * z_i, halved.
[[nodiscard]] double polygonArea(std::span<const Point2> polygon) noexcept;

// Ear clipping of a simple polygon (either winding). Returns index triples, every triangle with a
// positive polygonArea; collinear points may be dropped. Empty for fewer than 3 points.
[[nodiscard]] std::vector<u32> triangulatePolygon(std::span<const Point2> polygon);

} // namespace te::world
