#pragma once

// Game simulation: the track network (edited through commands, with undo/redo) and the
// player's train (te::dyn: loco + wagons with couplers, brakes and resistances).

#include "commands.hpp"
#include "demo_track.hpp"

#include "te/dyn/engine_def.hpp"
#include "te/dyn/train_system.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenery.hpp"
#include "te/world/scenario_file.hpp"

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace game {

struct DemoState {
    bool paused = false;
};

class DemoSim {
public:
    DemoSim();

    void tick(double dt, CommandQueue& commands);

    // Replaces the whole track (map load). Clears undo history and places a new train with its
    // front vehicle at `start` (default: middle of segment 0).
    void resetTrack(te::rail::TrackNetwork track, std::optional<te::rail::TrackPosition> start = {},
                    std::vector<te::world::PlatformPiece> platforms = {});

    // Places the scenario's consists on the current track (call after resetTrack). Bad consists
    // (unknown vehicle, gauge, segment, overlap) are skipped and reported; false if any was.
    // While a scenario is active, re-placement (vehicles, rail condition) re-applies it.
    bool applyScenario(const te::world::Scenario& s, std::string& error);
    [[nodiscard]] bool hasScenario() const noexcept { return m_scenario.has_value(); }
    // Vehicle viewer (Lokomotywownia): only lights, battery and pause commands are applied.
    void setViewOnly(bool on) noexcept { m_viewOnly = on; }
    // Depot engine test: the engine and its throttle work, the vehicle stays where it is.
    void setBench(bool on) noexcept { m_bench = on; }
    [[nodiscard]] bool bench() const noexcept { return m_bench; }
    [[nodiscard]] bool viewOnly() const noexcept { return m_viewOnly; }

    // Vehicle library (file stem -> definition); replaces built-ins of the same name and places
    // the trains again. Must be identical on every machine of a multiplayer session.
    void setVehicles(const std::vector<std::pair<std::string, te::dyn::VehicleDef>>& defs);
    // Default player train (loco first) and parked cut, as vehicle ids (from mods).
    void setConsists(std::vector<std::string> train, std::vector<std::string> cut);
    [[nodiscard]] const std::string& narrowLoco() const noexcept { return m_narrowLoco; }
    [[nodiscard]] te::u8 railCondition() const noexcept { return m_railCondition; }
    [[nodiscard]] te::u16 lightMask() const noexcept { return m_lightMask; }
    [[nodiscard]] bool horn() const noexcept { return m_horn != 0; }
    [[nodiscard]] te::u8 hornTones() const noexcept { return m_horn; }
    [[nodiscard]] bool instrumentLight() const noexcept { return m_instrumentLight; }
    [[nodiscard]] bool cabLight() const noexcept { return m_cabLight; }
    // Painting stem of a vehicle (from the scenario), "" = the model's default.
    [[nodiscard]] const std::string& skin(te::u32 vehicle) const {
        static const std::string kNone;
        const auto it = m_skins.find(vehicle);
        return it == m_skins.end() ? kNone : it->second;
    }
    [[nodiscard]] const std::map<std::string, te::dyn::VehicleDef>& vehicles() const noexcept { return m_vehicles; }
    void setEngines(std::map<std::string, te::dyn::EngineDef> engines) { m_engines = std::move(engines); }
    [[nodiscard]] const std::map<std::string, te::dyn::EngineDef>& engines() const noexcept { return m_engines; }
    void setGenerators(std::map<std::string, te::dyn::EngineDef> list) { m_generators = std::move(list); }
    void setGearboxes(std::map<std::string, te::dyn::EngineDef> list) { m_gearboxes = std::move(list); }
    void setTractionMotors(std::map<std::string, te::dyn::EngineDef> list) { m_tractionMotors = std::move(list); }
    [[nodiscard]] const std::map<std::string, te::dyn::EngineDef>& tractionMotors() const noexcept { return m_tractionMotors; }
    [[nodiscard]] const std::map<std::string, te::dyn::EngineDef>& generators() const noexcept { return m_generators; }
    [[nodiscard]] const std::map<std::string, te::dyn::EngineDef>& gearboxes() const noexcept { return m_gearboxes; }

    [[nodiscard]] te::TickIndex currentTick() const noexcept { return m_tick; }
    [[nodiscard]] const DemoState& state() const noexcept { return m_state; }
    // The train the player drives (valid only if hasVehicle()).
    [[nodiscard]] const te::dyn::Train& train() const { return *m_trains.findTrain(m_driver.vehicle); }
    [[nodiscard]] const te::dyn::TrainSystem& trains() const noexcept { return m_trains; }
    [[nodiscard]] te::u32 cabVehicle() const noexcept { return m_driver.vehicle; }
    [[nodiscard]] const te::dyn::TrainVehicle* cabVehicleState() const { return m_trains.findVehicle(m_driver.vehicle); }
    [[nodiscard]] const te::rail::TrackNetwork& track() const noexcept { return m_track; }
    [[nodiscard]] const std::vector<te::world::PlatformPiece>& platforms() const noexcept { return m_platforms; }
    [[nodiscard]] te::u64 platformVersion() const noexcept { return m_platformVersion; }
    [[nodiscard]] const std::vector<te::world::Prop>& props() const noexcept { return m_props; }
    [[nodiscard]] te::u64 propVersion() const noexcept { return m_propVersion; }
    void resetProps(std::vector<te::world::Prop> props);
    [[nodiscard]] const std::vector<te::world::VegetationZone>& zones() const noexcept { return m_zones; }
    [[nodiscard]] te::u64 zoneVersion() const noexcept { return m_zoneVersion; }
    void resetZones(std::vector<te::world::VegetationZone> zones);
    [[nodiscard]] const std::vector<te::world::Fence>& fences() const noexcept { return m_fences; }
    // Buildings, roads and loose trees of the map (editable by commands).
    void resetObjects(std::vector<te::world::Road> roads, std::vector<te::world::Building> buildings, std::vector<te::world::Tree> trees);
    [[nodiscard]] const std::vector<te::world::Road>& roads() const noexcept { return m_roads; }
    [[nodiscard]] const std::vector<te::world::Building>& buildings() const noexcept { return m_buildings; }
    [[nodiscard]] const std::vector<te::world::Tree>& trees() const noexcept { return m_trees; }
    [[nodiscard]] te::u64 objectVersion() const noexcept { return m_objectVersion; }
    // Ground paint (1 m cells, te::world::PaintCell), editable by commands.
    void resetPaint(std::vector<te::world::PaintCell> paint);
    [[nodiscard]] const std::vector<te::world::PaintCell>& paint() const noexcept { return m_paint; }
    [[nodiscard]] te::u64 paintVersion() const noexcept { return m_paintVersion; }
    [[nodiscard]] te::u64 fenceVersion() const noexcept { return m_fenceVersion; }
    void resetFences(std::vector<te::world::Fence> fences);
    // Bumped on every structural track change (not switch states): visuals rebuild on change.
    [[nodiscard]] te::u64 trackVersion() const noexcept { return m_trackVersion; }
    [[nodiscard]] bool canUndo() const noexcept { return !m_undo.empty(); }
    [[nodiscard]] bool canRedo() const noexcept { return !m_redo.empty(); }
    // Last rejected edit or switch command (shown in the panel).
    [[nodiscard]] const std::string& lastEditError() const noexcept { return m_lastEditError; }
    [[nodiscard]] bool hasVehicle() const noexcept { return m_trains.findTrain(m_driver.vehicle) != nullptr; }

private:
    void applyEdit(const LayTrackCommand& cmd);
    void applyEdit(const AddSwitchCommand& cmd);
    void applyEdit(const DeleteSegmentCommand& cmd);
    void applyEdit(const SetProfileCommand& cmd);
    void applyEdit(const ParallelTrackCommand& cmd);
    void applyEdit(const PasteTrackCommand& cmd);
    void applyEdit(const CrossoverCommand& cmd);
    void applyEdit(const LadderCommand& cmd);
    void applyEdit(const SetTrackNumberCommand& cmd);
    void applyEdit(const SetSwitchNumberCommand& cmd);
    void applyEdit(const BufferStopCommand& cmd);
    void applyEdit(const MoveEndCommand& cmd);
    void applyEdit(const ReshapeSegmentCommand& cmd);
    // After a compound edit: if it added validation errors, undo it and report `what`.
    bool keepIfValid(std::size_t errorsBefore, const char* what,
                     const std::vector<std::vector<te::rail::TrackAnchor>>& anchors);
    void applyPlatform(const AddPlatformCommand& cmd);
    void applyPlatform(const MovePlatformCommand& cmd);
    void applyPlatform(const DeletePlatformCommand& cmd);
    void applyProp(const AddPropCommand& cmd);
    void applyProp(const DeletePropCommand& cmd);
    void applyZone(const AddVegetationZoneCommand& cmd);
    void applyZone(const DeleteVegetationZoneCommand& cmd);
    void applyZone(const SetZoneDensityCommand& cmd);
    [[nodiscard]] int zoneAt(double x, double z) const;
    void applyObject(const MoveObjectCommand& cmd);
    void applyObject(const DeleteObjectCommand& cmd);
    void applyPaint(const PaintStrokeCommand& cmd);
    void applyFence(const AddFenceCommand& cmd);
    void applyFence(const DeleteFenceCommand& cmd);
    [[nodiscard]] bool isOccupied(te::rail::NodeId node) const;
    void pushUndo();
    struct Snapshot {
        std::vector<te::u8> track;
        std::vector<te::world::PlatformPiece> platforms;
        std::vector<te::world::Prop> props;
        std::vector<te::world::VegetationZone> zones;
        std::vector<te::world::Fence> fences;
        std::vector<te::world::Road> roads;
        std::vector<te::world::Building> buildings;
        std::vector<te::world::Tree> trees;
        std::vector<te::world::PaintCell> paint;
        te::u64 platformVersion = 0, propVersion = 0, zoneVersion = 0, fenceVersion = 0, objectVersion = 0, paintVersion = 0;
    };
    [[nodiscard]] Snapshot snapshot() const;
    void restore(const Snapshot& snapshot);
    void afterTrackChange(const std::vector<std::vector<te::rail::TrackAnchor>>& anchors);
    void placeTrains(te::rail::TrackPosition front);
    bool placeScenario(std::string& error);
    std::optional<te::world::Scenario> m_scenario;
    bool m_viewOnly = false;
    bool m_bench = false;
    std::string m_narrowLoco = "lxd2";
    std::vector<std::string> m_trainIds;
    std::vector<std::string> m_cutIds;
    te::u8 m_railCondition = 0;
    te::u16 m_lightMask = 0;
    te::u8 m_horn = 0;
    bool m_instrumentLight = false;
    bool m_cabLight = false;
    std::map<te::u32, std::string> m_skins;

    te::TickIndex m_tick = 0;
    te::rail::TrackNetwork m_track;
    te::u64 m_trackVersion = 1;
    std::vector<te::world::PlatformPiece> m_platforms;
    te::u64 m_platformVersion = 1;
    std::vector<te::world::Prop> m_props;
    te::u64 m_propVersion = 1;
    std::vector<te::world::VegetationZone> m_zones;
    te::u64 m_zoneVersion = 1;
    std::vector<te::world::Fence> m_fences;
    te::u64 m_fenceVersion = 1;
    std::vector<te::world::Road> m_roads;
    std::vector<te::world::Building> m_buildings;
    std::vector<te::world::Tree> m_trees;
    te::u64 m_objectVersion = 1;
    std::vector<te::world::PaintCell> m_paint;
    te::u64 m_paintVersion = 1;
    std::deque<Snapshot> m_undo;
    std::deque<Snapshot> m_redo;
    std::string m_lastEditError;
    DemoState m_state;
    [[nodiscard]] const te::dyn::VehicleDef& vehicle(const std::string& stem) const;
    std::map<std::string, te::dyn::VehicleDef> m_vehicles;
    std::map<std::string, te::dyn::EngineDef> m_engines;
    std::map<std::string, te::dyn::EngineDef> m_generators;
    std::map<std::string, te::dyn::EngineDef> m_gearboxes;
    std::map<std::string, te::dyn::EngineDef> m_tractionMotors;
    te::rail::TrackPosition m_start{};
    te::dyn::TrainSystem m_trains;
    te::dyn::Driver m_driver;
    te::dyn::TrainEvents m_events;
};

} // namespace game
