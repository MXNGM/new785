#pragma once

// Static station scenery from the generator (M5): grass, roads, buildings, trees. Flat terrain (y = 0).
// Data only; game/src turns it into meshes and instance sets.

#include "te/core/types.hpp"
#include "te/world/terrain.hpp"

#include <span>
#include <string>
#include <vector>

namespace te::world {

inline constexpr int kTreeVariants = 4; // 0 deciduous, 1 conifer, 2 bush, 3 grass tuft
inline constexpr int kGrassVariant = 3;

struct Point2 {
    double x = 0, z = 0;
};

struct GroundPolygon {
    std::vector<Point2> points;
};

// Ground paint: 1 m cells over the grass, cell (x, z) covers [x, x+1) x [z, z+1) metres.
// Materials: 1 sand, 2 grass, 3 stone (gravel), 4 asphalt, 5 farmland (ploughed), 6 concrete (paving), 7 bare earth.
// Kept sorted by (z, x), one entry per painted cell.
inline constexpr int kPaintMaterials = 7;
inline constexpr double kPaintMaxRadius = 25.0;
struct PaintCell {
    i16 x = 0, z = 0;
    u8 material = 0;
    friend bool operator==(const PaintCell&, const PaintCell&) = default;
};
// Paints discs of `radius` along the polyline (material 0 erases). Returns the number of cells changed.
usize paintStroke(std::vector<PaintCell>& paint, std::span<const Point2> points, double radius, u8 material);

struct Road {
    double width = 6.0;
    std::vector<Point2> points;
};

struct Building {
    double height = 9.0; // walls
    std::vector<Point2> points;
    double roof = 0.0; // > 0: gable roof, ridge this high above the walls, along the longer side
    std::string cls;   // building class (pack tiling_texture/facades.txt), empty = legacy facade atlas
};

// Fence along a polyline: 0 metal mesh, 1 concrete slabs, 2 brick, 3 wood, 4 hedge (models: pack/<pack>/fence/fences.txt).
inline constexpr int kFenceKinds = 5;
struct Fence {
    int kind = 0;
    std::vector<Point2> points;
};

// Small object from pack/<pack>/prop/<model>/<model>.glb (bins, barrels, boxes), standing on the ground.
struct Prop {
    std::string model;
    double x = 0, z = 0;
    double yaw = 0; // radians, about +y
    double height = 0, diameter = 0; // metres, 0 = model size (scaled models: pack points.txt)
    double elevation = 0;            // metres above the ground (a prop standing on a roof)
};

struct Tree {
    double x = 0, z = 0;
    u8 variant = 0;
};

// Vegetation zone: trees inside the polygon at `density` per hectare, placed from a hash of a world grid
// (looks random, same on every load). density 0 = clearing: no zone trees inside. Where zones overlap,
// the later one wins (editor zones are appended last).
inline constexpr double kMaxVegetationDensity = 400.0;
struct VegetationZone {
    double density = 10.0;
    std::vector<Point2> points;
};

// Label of a signal box ("ŁC") hanging `top` metres above the ground at (x, z).
struct SignalBox {
    double x = 0.0, z = 0.0, top = 4.0;
    std::string name;
};

struct Scenery {
    std::vector<GroundPolygon> ground;
    std::vector<Road> roads;
    std::vector<Building> buildings;
    std::vector<Tree> trees;
    std::vector<Fence> fences;           // moved into the simulation on load (editable by commands)
    std::vector<VegetationZone> zones; // moved into the simulation on load (editable by commands)
    std::vector<Prop> props; // moved into the simulation on load (editable by commands)
    std::vector<PaintCell> paint; // moved into the simulation on load (editable by commands)
    Terrain terrain;              // empty = flat ground (y = 0)
    std::vector<SignalBox> signalBoxes; // label above a signal box building
    [[nodiscard]] bool empty() const noexcept {
        return ground.empty() && roads.empty() && buildings.empty() && trees.empty() && fences.empty() && zones.empty() &&
               paint.empty();
    }
};

// Signed area in (x, z): sum of x_i * z_(i+1) - x_(i+1) * z_i, halved.
[[nodiscard]] double polygonArea(std::span<const Point2> polygon) noexcept;

// Even-odd test of (x, z) against a polygon (either winding).
[[nodiscard]] bool pointInPolygon(std::span<const Point2> polygon, double x, double z) noexcept;

// The map object under (x, z): a loose tree within 2 m first, then a building (inside or within 1 m),
// then a road (within half its width + 1 m). kind 0 = nothing.
enum class ObjectKind : u8 { None, Tree, Building, Road };
struct ObjectPick {
    ObjectKind kind = ObjectKind::None;
    usize index = 0;
};
[[nodiscard]] ObjectPick pickObject(std::span<const Road> roads, std::span<const Building> buildings, std::span<const Tree> trees,
                                    double x, double z) noexcept;
// Points turned by angleDeg about their centre (+ = from +X towards +Z), then shifted by (dx, dz).
void transformPoints(std::vector<Point2>& points, double dx, double dz, double angleDeg) noexcept;

// Ear clipping of a simple polygon (either winding). Returns index triples, every triangle with a
// positive polygonArea; collinear points may be dropped. Empty for fewer than 3 points.
[[nodiscard]] std::vector<u32> triangulatePolygon(std::span<const Point2> polygon);

} // namespace te::world
