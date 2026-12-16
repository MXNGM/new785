#include "demo_sim.hpp"

#include "te/core/log.hpp"
#include "te/core/profiler.hpp"
#include "te/dyn/vehicle_io.hpp"
#include "te/rail/curve_builders.hpp"
#include "te/rail/station_layout.hpp"
#include "te/rail/supported_gauges.hpp"
#include "te/rail/track_profile.hpp"
#include "te/rail/track_io.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <format>

namespace game {
namespace {
constexpr std::size_t kMaxUndo = 64;
constexpr double kSnapTolerance = 0.05; // free-end lookup for commands [m]

std::optional<te::rail::EndRef> freeEndAt(const te::rail::TrackNetwork& track, const glm::dvec3& p) {
    for (const te::rail::EndRef& e : track.freeEnds()) {
        if (glm::length(track.endPosition(e) - p) <= kSnapTolerance) return e;
    }
    return std::nullopt;
}

std::optional<te::rail::TurnoutType> turnoutType(const TurnoutGeometry& g) {
    const double ratio = g.angle > 0.0 ? 1.0 / std::tan(g.angle) : 0.0;
    if (g.radius < 60.0 || g.radius > 3000.0 || ratio < 4.49 || ratio > 30.01) return std::nullopt;
    return te::rail::TurnoutType{"", g.radius, g.angle};
}

std::optional<te::rail::NodeId> switchNear(const te::rail::TrackNetwork& track, const glm::dvec3& p, double maxDistance) {
    std::optional<te::rail::NodeId> best;
    double bestD = maxDistance;
    for (te::rail::NodeId i = 0; i < track.nodes().size(); ++i) {
        const te::rail::TrackNode& n = track.node(i);
        if (n.kind != te::rail::NodeKind::Switch) continue;
        const glm::dvec3 q = track.endPosition(n.ends[0]);
        const double d = std::hypot(q.x - p.x, q.z - p.z);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}
} // namespace

DemoSim::DemoSim() {
    for (auto& [stem, def] : te::dyn::builtinVehicles()) {
        if (stem == "sm42" && te::rail::isSupportedGauge(def.gauge)) m_vehicles[stem] = def;
    }
    placeTrains(buildDemoTrack(m_track));
}

void DemoSim::setVehicles(const std::vector<std::pair<std::string, te::dyn::VehicleDef>>& defs) {
    if (!defs.empty()) m_vehicles.clear();
    for (const auto& [stem, def] : defs) {
        if (te::rail::isSupportedGauge(def.gauge)) m_vehicles[stem] = def;
    }
    if (!m_track.segments().empty()) placeTrains(m_start);
}

void DemoSim::setConsists(std::vector<std::string> train, std::vector<std::string> cut) {
    m_trainIds = std::move(train);
    m_cutIds = std::move(cut);
    if (!m_track.segments().empty() && m_start.segment < m_track.segments().size()) placeTrains(m_start);
}

const te::dyn::VehicleDef& DemoSim::vehicle(const std::string& stem) const {
    const auto it = m_vehicles.find(stem);
    TE_ASSERT(it != m_vehicles.end());
    return it->second;
}

void DemoSim::resetTrack(te::rail::TrackNetwork track, std::optional<te::rail::TrackPosition> start,
                         std::vector<te::world::PlatformPiece> platforms) {
    m_track = std::move(track);
    m_platforms = std::move(platforms);
    ++m_platformVersion;
    m_undo.clear();
    m_redo.clear();
    ++m_trackVersion;
    m_scenario.reset();
    if (start && start->segment < m_track.segments().size()) {
        placeTrains(*start);
    } else {
        m_trains.clear();
        afterTrackChange({}); // no trains: default placement
    }
}

void DemoSim::placeTrains(te::rail::TrackPosition front) {
    using namespace te::dyn;
    // Player: loco + 2 loaded + 2 empty wagons. Ahead of it, a cut of 3 wagons standing on
    // the same track (to run into, couple and push).
    m_start = front;
    if (m_scenario) {
        std::string error;
        if (!placeScenario(error)) TE_LOG_WARN("sim", "scenario: {}", error);
        return;
    }
    const bool standard = m_track.segment(front.segment).gauge > 1.2;
    if (!te::rail::isSupportedGauge(m_track.segment(front.segment).gauge)) {
        m_trains.clear();
        return;
    }
    std::vector<VehicleDef> defs;
    std::vector<VehicleDef> cut;
    if (standard) {
        auto known = [&](const std::vector<std::string>& ids) {
            return !ids.empty() && std::all_of(ids.begin(), ids.end(), [&](const std::string& id) { return m_vehicles.contains(id); });
        };
        if (known(m_trainIds) && vehicle(m_trainIds.front()).powered()) {
            for (const std::string& id : m_trainIds) defs.push_back(vehicle(id));
        } else {
            // No consist from mods: the first loco and the first wagons of the library.
            for (const auto& [id, def] : m_vehicles) {
                if (def.powered() && defs.empty()) defs.push_back(def);
            }
            for (const auto& [id, def] : m_vehicles) {
                if (!def.powered() && !defs.empty() && defs.size() < 5) defs.push_back(def);
            }
        }
        if (known(m_cutIds)) {
            for (const std::string& id : m_cutIds) cut.push_back(vehicle(id));
        }
        if (defs.empty()) {
            m_trains.clear();
            return;
        }
    } else if (m_vehicles.contains(m_narrowLoco)) {
        defs.push_back(vehicle(m_narrowLoco));
    }
    if (defs.empty()) {
        m_trains.clear();
        return;
    }
    // A loco with no brake pipe valve (WLs150: independent brake only) hauls wagons with hand brakes
    // only, so their distributors are taken out (an unfed pipe would apply them).
    if (defs.front().air.driverValve == DriverValve::None) {
        for (std::size_t i = 1; i < defs.size(); ++i) defs[i].air.distributor = Distributor::None;
    }
    m_trains.clear();
    m_driver.vehicle = m_trains.add(te::dyn::placeTrain(m_track, front, defs));
    m_driver.controls.notch = 0;

    const auto ahead = m_track.advance(front, 120.0);
    if (!ahead.blocked && !cut.empty()) {
        Train parked = te::dyn::placeTrain(m_track, ahead.position, cut);
        if (parked.vehicles.size() == cut.size()) {
            // Parked properly: hand brake wound on the middle wagon.
            parked.vehicles[parked.vehicles.size() / 2].handbrakeOn = true;
            parked.vehicles[parked.vehicles.size() / 2].handbrake = 1.0;
            m_trains.add(std::move(parked));
        }
    }
}

bool DemoSim::applyScenario(const te::world::Scenario& s, std::string& error) {
    m_scenario = s;
    return placeScenario(error);
}

bool DemoSim::placeScenario(std::string& error) {
    using namespace te::dyn;
    error.clear();
    auto fail = [&](std::size_t i, const std::string& what) {
        error += std::format("{}consist {}: {}", error.empty() ? "" : "; ", i, what);
    };
    struct Span {
        te::rail::SegmentId segment;
        double from, to;
    };
    std::vector<std::vector<Span>> placed;
    m_skins.clear();
    m_trains.clear();
    m_driver = {};
    te::u32 fallback = 0;
    te::u32 anyVehicle = 0;
    bool anyPlayer = false;
    bool playerFound = false;
    for (std::size_t i = 0; i < m_scenario->consists.size(); ++i) {
        const te::world::ScenarioConsist& c = m_scenario->consists[i];
        if (c.front.segment >= m_track.segments().size() || c.front.s < 0.0 ||
            c.front.s > m_track.segment(c.front.segment).curve.length()) {
            fail(i, "segment out of range");
            continue;
        }
        const double gauge = m_track.segment(c.front.segment).gauge;
        if (!te::rail::isSupportedGauge(gauge)) {
            fail(i, "unsupported gauge");
            continue;
        }
        std::vector<VehicleDef> defs;
        for (const std::string& id : c.vehicles) {
            const auto it = m_vehicles.find(id);
            if (it == m_vehicles.end()) {
                fail(i, "unknown vehicle " + id);
                break;
            }
            if (std::abs(it->second.gauge - gauge) > 0.01) {
                fail(i, "gauge of " + id + " does not match the track");
                break;
            }
            defs.push_back(it->second);
            if (const std::size_t k = defs.size() - 1; k < c.air.size() && !c.air[k].empty()) (void)te::dyn::applyAirCondition(defs.back(), c.air[k]);
            if (const std::size_t k = defs.size() - 1; k < c.generators.size() && !c.generators[k].empty()) {
                const auto gen = m_generators.find(c.generators[k]);
                if (gen == m_generators.end()) {
                    fail(i, "unknown generator " + c.generators[k]);
                    break;
                }
                if (auto r = te::dyn::applyGenerator(defs.back(), gen->second); !r) {
                    fail(i, id + ": " + r.error().message);
                    break;
                }
            }
            if (const std::size_t k = defs.size() - 1; k < c.tractionMotors.size() && !c.tractionMotors[k].empty()) {
                const auto tm = m_tractionMotors.find(c.tractionMotors[k]);
                if (tm == m_tractionMotors.end()) {
                    fail(i, "unknown traction motor " + c.tractionMotors[k]);
                    break;
                }
                if (auto r = te::dyn::applyTractionMotor(defs.back(), tm->second); !r) {
                    fail(i, id + ": " + r.error().message);
                    break;
                }
            }
            if (const std::size_t k = defs.size() - 1; k < c.gearboxes.size() && !c.gearboxes[k].empty()) {
                const auto gbx = m_gearboxes.find(c.gearboxes[k]);
                if (gbx == m_gearboxes.end()) {
                    fail(i, "unknown gearbox " + c.gearboxes[k]);
                    break;
                }
                (void)te::dyn::applyGearbox(defs.back(), gbx->second);
            }
            if (const std::size_t k = defs.size() - 1; k < c.engines.size() && !c.engines[k].empty()) {
                const auto eng = m_engines.find(c.engines[k]);
                if (eng == m_engines.end()) {
                    fail(i, "unknown engine " + c.engines[k]);
                    break;
                }
                if (auto r = te::dyn::applyEngine(defs.back(), eng->second); !r) {
                    fail(i, id + ": " + r.error().message);
                    break;
                }
            }
        }
        if (defs.size() != c.vehicles.size()) continue;
        Train train = placeTrain(m_track, c.front, defs);
        if (train.vehicles.size() != defs.size()) {
            fail(i, "does not fit on the track");
            continue;
        }
        std::vector<Span> spans;
        for (const TrainVehicle& v : train.vehicles) {
            spans.push_back({v.pos.segment, v.pos.s - v.def.length * 0.5, v.pos.s + v.def.length * 0.5});
        }
        const bool overlaps = std::any_of(placed.begin(), placed.end(), [&](const std::vector<Span>& other) {
            for (const Span& a : spans) {
                for (const Span& b : other) {
                    if (a.segment == b.segment && a.from < b.to && b.from < a.to) return true;
                }
            }
            return false;
        });
        if (overlaps) {
            fail(i, "overlaps another consist");
            continue;
        }
        placed.push_back(std::move(spans));
        if (c.handbrake) {
            for (TrainVehicle& v : train.vehicles) {
                v.handbrakeOn = true;
                v.handbrake = 1.0;
            }
        }
        const auto powered = std::find_if(train.vehicles.begin(), train.vehicles.end(),
                                          [](const TrainVehicle& v) { return v.def.powered(); });
        const auto poweredIndex = static_cast<te::u32>(powered - train.vehicles.begin());
        const bool hasPowered = powered != train.vehicles.end();
        const te::u32 first = m_trains.add(std::move(train));
        for (std::size_t k = 0; k < c.skins.size() && k < c.vehicles.size(); ++k) {
            if (!c.skins[k].empty()) m_skins[first + static_cast<te::u32>(k)] = c.skins[k];
        }
        if (anyVehicle == 0 || (c.player && !anyPlayer)) anyVehicle = first;
        anyPlayer = anyPlayer || c.player;
        if (!hasPowered) continue;
        if (c.player && !playerFound) {
            m_driver.vehicle = first + poweredIndex;
            playerFound = true;
        } else if (fallback == 0) {
            fallback = first + poweredIndex;
        }
    }
    if (!playerFound) m_driver.vehicle = fallback != 0 ? fallback : anyVehicle;
    if (m_scenario->noPlayer) m_driver = {};
    return error.empty();
}

void DemoSim::tick(double dt, CommandQueue& commands) {
    TE_PROFILE_ZONE();
    ++m_tick;
    commands.consume(m_tick, [this](const CommandQueue::Entry& e) {
        std::visit(
            [this](const auto& cmd) {
                using T = std::decay_t<decltype(cmd)>;
                if (m_viewOnly) {
                    if constexpr (std::is_same_v<T, LocoSwitchCommand>) {
                        if (!m_bench && cmd.which != LocoSwitch::Battery) return;
                    } else if constexpr (std::is_same_v<T, SetThrottleCommand> || std::is_same_v<T, AutostartCommand> || std::is_same_v<T, SetHornCommand>) {
                        if (!m_bench) return;
                    } else if constexpr (!std::is_same_v<T, SetLightsCommand> && !std::is_same_v<T, SetCabLightsCommand> &&
                                         !std::is_same_v<T, SetPausedCommand>) {
                        return;
                    }
                }
                if constexpr (std::is_same_v<T, SetThrottleCommand>) {
                    const te::dyn::TrainVehicle* cab = m_trains.findVehicle(m_driver.vehicle);
                    const int lowest = cab ? -cab->def.brakeNotches : 0;
                    const int before = m_driver.controls.notch;
                    m_driver.controls.notch = std::clamp<int>(cmd.notch, lowest, cab ? cab->def.notches : 0);
                    if (m_driver.controls.notch < 0) {
                        m_driver.controls.air.independent = -m_driver.controls.notch / static_cast<double>(-lowest);
                    } else if (before < 0) {
                        m_driver.controls.air.independent = 0.0;
                    }
                } else if constexpr (std::is_same_v<T, SetBrakeValveCommand>) {
                    m_driver.controls.air.valve = static_cast<te::dyn::ValvePosition>(
                        std::min<int>(cmd.position, static_cast<int>(te::dyn::ValvePosition::Emergency)));
                    m_driver.controls.air.service = std::min<int>(cmd.service, 100) / 100.0;
                } else if constexpr (std::is_same_v<T, SetIndependentBrakeCommand>) {
                    m_driver.controls.air.independent = std::min<int>(cmd.percent, 100) / 100.0;
                } else if constexpr (std::is_same_v<T, SetReleaserCommand>) {
                    m_driver.controls.air.releaser = cmd.held;
                } else if constexpr (std::is_same_v<T, SetCabLightsCommand>) {
                    m_instrumentLight = cmd.instruments;
                    m_cabLight = cmd.cab;
                } else if constexpr (std::is_same_v<T, SetHornCommand>) {
                    m_horn = cmd.tones;
                } else if constexpr (std::is_same_v<T, SetSandCommand>) {
                    m_driver.controls.sand = cmd.held;
                } else if constexpr (std::is_same_v<T, SetLightsCommand>) {
                    m_lightMask = static_cast<te::u16>(cmd.mask & 0x0fffu);
                } else if constexpr (std::is_same_v<T, SetRailConditionCommand>) {
                    static constexpr double kFactor[] = {1.0, 0.6, 0.3};
                    m_railCondition = std::min<te::u8>(cmd.condition, 2);
                    m_trains.setRailAdhesion(kFactor[m_railCondition]);
                } else if constexpr (std::is_same_v<T, SetNarrowLocoCommand>) {
                    m_narrowLoco = cmd.loco == 1 ? "wls150" : "lxd2";
                    if (!m_track.segments().empty() && m_start.segment < m_track.segments().size()) placeTrains(m_start);
                } else if constexpr (std::is_same_v<T, SetReverserCommand>) {
                    // Changing direction under way is refused (as a real reverser interlock).
                    if (!hasVehicle() || std::abs(train().speed()) < 0.1 || cmd.direction == 0) {
                        m_driver.controls.reverser = static_cast<te::i8>(std::clamp<int>(cmd.direction, -1, 1));
                    } else {
                        m_lastEditError = "reverser: stop the train first";
                    }
                } else if constexpr (std::is_same_v<T, CouplingCommand>) {
                    if (!m_trains.setCoupled(cmd.vehicle, cmd.couple)) {
                        m_lastEditError = cmd.couple ? "sprzeganie: zderzaki musza sie stykac" : "rozprzeganie: brak sprzegu";
                    }
                } else if constexpr (std::is_same_v<T, HoseCommand>) {
                    if (!m_trains.setHoses(cmd.vehicle, cmd.joined)) m_lastEditError = "weze: najpierw sprzegnij";
                } else if constexpr (std::is_same_v<T, CockCommand>) {
                    (void)m_trains.setCock(cmd.vehicle, cmd.rear, cmd.open);
                } else if constexpr (std::is_same_v<T, HandbrakeCommand>) {
                    if (!m_trains.setHandbrake(cmd.vehicle, cmd.on)) m_lastEditError = "brak hamulca recznego";
                } else if constexpr (std::is_same_v<T, TakeCabCommand>) {
                    const te::dyn::TrainVehicle* v = m_trains.findVehicle(cmd.vehicle);
                    const te::dyn::Train* t = m_trains.findTrain(cmd.vehicle);
                    if (v && t && v->def.powered() && std::abs(t->speed()) < 0.1) {
                        m_driver.vehicle = cmd.vehicle;
                        m_driver.controls = {};
                    } else {
                        m_lastEditError = "zmiana kabiny: tylko lokomotywa i na postoju";
                    }
                } else if constexpr (std::is_same_v<T, LocoSwitchCommand>) {
                    te::dyn::TrainVehicle* v = m_trains.findVehicleMut(cmd.vehicle);
                    if (!v || !v->def.diesel.present) {
                        m_lastEditError = "przelacznik: brak silnika spalinowego";
                    } else {
                        te::dyn::DieselState& d = v->diesel;
                        switch (cmd.which) {
                        case LocoSwitch::Battery:
                            d.batteryOn = cmd.on;
                            if (!cmd.on) d.fuelPumpOn = d.oilPumpOn = false;
                            break;
                        case LocoSwitch::FuelPump: d.fuelPumpOn = cmd.on && d.batteryOn; break;
                        case LocoSwitch::OilPump: d.oilPumpOn = cmd.on && d.batteryOn; break;
                        case LocoSwitch::Starter: d.starterHeld = cmd.on; break;
                        case LocoSwitch::Stop: d.stopHeld = cmd.on; break;
                        case LocoSwitch::Vigilance: d.vigilanceOn = cmd.on; break;
                        }
                    }
                } else if constexpr (std::is_same_v<T, VigilanceCommand>) {
                    te::dyn::TrainVehicle* v = m_trains.findVehicleMut(cmd.vehicle);
                    if (v && v->def.diesel.present) te::dyn::pressVigilance(v->diesel, v->v);
                } else if constexpr (std::is_same_v<T, AutostartCommand>) {
                    te::dyn::TrainVehicle* v = m_trains.findVehicleMut(cmd.vehicle);
                    if (v && v->def.diesel.present) te::dyn::startDieselInstantly(v->def.diesel, v->diesel);
                } else if constexpr (std::is_same_v<T, AddPlatformCommand> || std::is_same_v<T, MovePlatformCommand> ||
                                     std::is_same_v<T, DeletePlatformCommand>) {
                    applyPlatform(cmd);
                } else if constexpr (std::is_same_v<T, AddPropCommand> || std::is_same_v<T, DeletePropCommand>) {
                    applyProp(cmd);
                } else if constexpr (std::is_same_v<T, AddVegetationZoneCommand> || std::is_same_v<T, DeleteVegetationZoneCommand> ||
                                     std::is_same_v<T, SetZoneDensityCommand>) {
                    applyZone(cmd);
                } else if constexpr (std::is_same_v<T, AddFenceCommand> || std::is_same_v<T, DeleteFenceCommand>) {
                    applyFence(cmd);
                } else if constexpr (std::is_same_v<T, MoveObjectCommand> || std::is_same_v<T, DeleteObjectCommand>) {
                    applyObject(cmd);
                } else if constexpr (std::is_same_v<T, PaintStrokeCommand>) {
                    applyPaint(cmd);
                } else if constexpr (std::is_same_v<T, SetPausedCommand>) {
                    m_state.paused = cmd.paused;
                } else if constexpr (std::is_same_v<T, SetSwitchCommand>) {
                    // Interlocking basics: points under a vehicle are locked.
                    if (isOccupied(cmd.node)) {
                        m_lastEditError = std::format("zwrotnica {} zajeta", m_track.node(cmd.node).number);
                    } else {
                        m_lastEditError.clear();
                        m_track.setSwitch(cmd.node, static_cast<te::rail::SwitchState>(cmd.state));
                    }
                } else if constexpr (std::is_same_v<T, EditUndoCommand>) {
                    if (!m_undo.empty()) {
                        m_redo.push_back(snapshot());
                        restore(m_undo.back());
                        m_undo.pop_back();
                    }
                } else if constexpr (std::is_same_v<T, EditRedoCommand>) {
                    if (!m_redo.empty()) {
                        m_undo.push_back(snapshot());
                        restore(m_redo.back());
                        m_redo.pop_back();
                    }
                } else {
                    applyEdit(cmd);
                }
            },
            e.command);
    });

    if (m_state.paused || !hasVehicle()) {
        for (te::dyn::Train& t : m_trains.trains()) {
            for (te::dyn::TrainVehicle& v : t.vehicles) {
                v.previous = v.pos; // nothing moves: no interpolation
                v.lastMove = 0.0;
            }
        }
        return;
    }
    m_events.runThrough.clear();
    m_events.impacts.clear();
    m_trains.step(m_track, dt, {&m_driver, 1}, &m_events);
    if (m_viewOnly && m_bench) {
        for (te::dyn::Train& t : m_trains.trains()) {
            for (te::dyn::TrainVehicle& v : t.vehicles) v.v = 0.0;
        }
    }
    for (const auto& hit : m_events.impacts) {
        if (std::abs(hit.speed) > 0.5) {
            m_lastEditError = std::format("najechanie na sklad: {:.1f} km/h", std::abs(hit.speed) * 3.6);
        }
    }
    for (const te::rail::NodeId node : m_events.runThrough) {
        m_lastEditError = std::format("zwrotnica {} rozpruta", m_track.node(node).number);
    }
}

bool DemoSim::isOccupied(te::rail::NodeId node) const { return m_trains.occupies(m_track, node); }

DemoSim::Snapshot DemoSim::snapshot() const {
    return {te::rail::serializeTrack(m_track), m_platforms, m_props, m_zones, m_fences, m_roads, m_buildings, m_trees, m_paint,
            m_platformVersion, m_propVersion, m_zoneVersion, m_fenceVersion, m_objectVersion, m_paintVersion};
}

void DemoSim::pushUndo() {
    m_undo.push_back(snapshot());
    if (m_undo.size() > kMaxUndo) m_undo.pop_front();
    m_redo.clear();
}

void DemoSim::restore(const Snapshot& snap) {
    if (snap.platformVersion != m_platformVersion) {
        m_platforms = snap.platforms;
        ++m_platformVersion;
    }
    if (snap.propVersion != m_propVersion) {
        m_props = snap.props;
        ++m_propVersion;
    }
    if (snap.zoneVersion != m_zoneVersion) {
        m_zones = snap.zones;
        ++m_zoneVersion;
    }
    if (snap.fenceVersion != m_fenceVersion) {
        m_fences = snap.fences;
        ++m_fenceVersion;
    }
    if (snap.objectVersion != m_objectVersion) {
        m_roads = snap.roads;
        m_buildings = snap.buildings;
        m_trees = snap.trees;
        ++m_objectVersion;
    }
    if (snap.paintVersion != m_paintVersion) {
        m_paint = snap.paint;
        ++m_paintVersion;
    }
    if (snap.track == te::rail::serializeTrack(m_track)) return;
    const auto anchors = m_trains.anchor(m_track);
    auto track = te::rail::deserializeTrack(snap.track);
    if (!track) {
        TE_LOG_ERROR("sim", "undo: {}", track.error().message);
        return;
    }
    m_track = std::move(track).value();
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyEdit(const LayTrackCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    std::optional<EndRef> fromEnd, toEnd;
    if (cmd.snapFrom && !(fromEnd = freeEndAt(m_track, cmd.from))) {
        m_lastEditError = "lay: start end no longer free";
        return;
    }
    if (cmd.snapTo && !(toEnd = freeEndAt(m_track, cmd.to))) {
        m_lastEditError = "lay: target end no longer free";
        return;
    }
    const glm::dvec3 startDir =
        fromEnd ? outwardDirection(m_track.segment(fromEnd->segment), fromEnd->end) : glm::dvec3(0.0);
    CurvePlan plan;
    if (toEnd) {
        const glm::dvec3 p1 = m_track.endPosition(*toEnd);
        const glm::dvec3 d0 = fromEnd ? startDir : glm::normalize(p1 - cmd.from);
        plan = planConnection(cmd.from, d0, p1, -outwardDirection(m_track.segment(toEnd->segment), toEnd->end));
    } else {
        plan = planTrack(cmd.from, startDir, cmd.to);
    }
    if (!plan.valid) {
        m_lastEditError = std::string("lay: ") + plan.problem;
        return;
    }
    const auto anchors = m_trains.anchor(m_track);
    const double gauge = fromEnd ? m_track.segment(fromEnd->segment).gauge : cmd.gauge;
    if (!isSupportedGauge(gauge)) {
        m_lastEditError = "lay: gauge not supported (only 1435 mm)";
        return;
    }
    if (toEnd && std::abs(m_track.segment(toEnd->segment).gauge - gauge) > 1e-6) {
        m_lastEditError = "lay: cannot connect different gauges";
        return;
    }
    pushUndo();
    SegmentId prev = kInvalidId;
    for (const CubicCurve& piece : plan.pieces) {
        const SegmentId id = m_track.addSegment(piece, gauge);
        if (prev == kInvalidId) {
            if (fromEnd) m_track.connect(*fromEnd, {id, End::Start});
        } else {
            m_track.connect({prev, End::Finish}, {id, End::Start});
        }
        prev = id;
    }
    if (toEnd) m_track.connect({prev, End::Finish}, *toEnd);
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyEdit(const AddSwitchCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    const auto hit = m_track.nearest(cmd.point, 0.5);
    if (!hit) {
        m_lastEditError = "switch: no track at the point";
        return;
    }
    const TrackSegment& seg = m_track.segment(hit->segment);
    if (hit->s < 2.0 || hit->s > seg.curve.length() - 2.0) {
        m_lastEditError = "switch: too close to a segment end";
        return;
    }
    const auto type = turnoutType(cmd.turnout);
    if (!type) {
        m_lastEditError = "switch: turnout R 60..3000 m, 1:4.5..1:30";
        return;
    }
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    const glm::dvec3 p = seg.curve.position(hit->s);
    const glm::dvec3 dir = seg.curve.tangent(hit->s) * (cmd.reverse ? -1.0 : 1.0);
    const te::u16 number = m_track.nextSwitchNumber();
    const NodeId sw = m_track.insertSwitch(hit->segment, hit->s, cmd.reverse, turnoutBranch(p, dir, cmd.left, *type));
    m_track.setSwitchNumber(sw, number);
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyEdit(const DeleteSegmentCommand& cmd) {
    m_lastEditError.clear();
    const auto hit = m_track.nearest(cmd.point, 2.0);
    if (!hit) {
        m_lastEditError = "delete: no track at the point";
        return;
    }
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    m_track.removeSegment(hit->segment);
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyEdit(const ParallelTrackCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    const auto hit = m_track.nearest(cmd.point, 2.0);
    if (!hit) {
        m_lastEditError = "parallel: no track at the point";
        return;
    }
    if (std::abs(cmd.offset) < 2.5 || std::abs(cmd.offset) > 30.0) {
        m_lastEditError = "parallel: spacing must be 2.5 to 30 m";
        return;
    }
    const TrackSegment seg = m_track.segment(hit->segment);
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    const SegmentId id = m_track.addSegment(offsetCurve(seg.curve, cmd.offset), seg.gauge);
    m_track.setSegmentCant(id, seg.cantStart, seg.cantEnd);
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyEdit(const PasteTrackCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    std::vector<SegmentId> picked;
    for (te::u32 i = 0; i < std::min<te::u32>(cmd.count, kMaxPasteSegments); ++i) {
        if (const auto hit = m_track.nearest(cmd.picks[i], 0.5)) {
            if (std::find(picked.begin(), picked.end(), hit->segment) == picked.end()) picked.push_back(hit->segment);
        }
    }
    if (picked.empty()) {
        m_lastEditError = "paste: nothing selected";
        return;
    }
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    const double angle = glm::radians(cmd.angleDeg);
    std::map<SegmentId, SegmentId> copy;
    for (const SegmentId id : picked) {
        const TrackSegment seg = m_track.segment(id);
        const SegmentId n = m_track.addSegment(transformedCurve(seg.curve, cmd.from, cmd.to, angle), seg.gauge);
        m_track.setSegmentCant(n, seg.cantStart, seg.cantEnd);
        copy[id] = n;
    }
    auto mapped = [&](const EndRef& e) { return EndRef{copy.at(e.segment), e.end}; };
    auto all = [&](const TrackNode& n, int count) {
        for (int i = 0; i < count; ++i) {
            if (!copy.contains(n.ends[static_cast<size_t>(i)].segment)) return false;
        }
        return true;
    };
    const std::vector<TrackNode> nodes = m_track.nodes();
    for (const TrackNode& n : nodes) {
        if (n.kind == NodeKind::Joint && all(n, 2)) {
            m_track.connect(mapped(n.ends[0]), mapped(n.ends[1]));
        } else if (n.kind == NodeKind::Switch && all(n, 3)) {
            const NodeId sw = m_track.addSwitch(mapped(n.ends[0]), mapped(n.ends[1]), mapped(n.ends[2]));
            m_track.setSwitch(sw, n.state);
            m_track.setSwitchNumber(sw, cmd.move ? n.number : m_track.nextSwitchNumber());
        }
    }
    if (cmd.move) {
        std::vector<SegmentId> old = picked;
        std::sort(old.begin(), old.end(), std::greater<>());
        for (const SegmentId id : old) m_track.removeSegment(id);
    }
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyEdit(const SetProfileCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    const auto hit = m_track.nearest(cmd.point, 2.0);
    if (!hit) {
        m_lastEditError = "profile: no track at the point";
        return;
    }
    const SegmentId id = hit->segment;
    const TrackSegment seg = m_track.segment(id);
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    if (cmd.setCant) {
        const double a = std::clamp(cmd.cantStartMm / 1000.0, -kMaxCant, kMaxCant);
        const double b = std::clamp(cmd.cantEndMm / 1000.0, -kMaxCant, kMaxCant);
        m_track.setSegmentCant(id, a, b);
    }
    if (cmd.setGrade) {
        const auto& p = seg.curve.controlPoints();
        const double length = seg.curve.length();
        const double dy = cmd.gradePermille * 0.001 * length - (p[3].y - p[0].y);
        auto q = p;
        q[3].y = p[0].y + cmd.gradePermille * 0.001 * length;
        q[1].y = p[0].y + (q[3].y - p[0].y) / 3.0;
        q[2].y = p[0].y + (q[3].y - p[0].y) * 2.0 / 3.0;
        m_track.setSegmentCurve(id, CubicCurve(q[0], q[1], q[2], q[3]));
        // Whatever hangs on the finish end follows, so the rails stay joined.
        const NodeId node = seg.nodes[static_cast<size_t>(End::Finish)];
        if (node != kInvalidId) {
            const TrackNode n = m_track.node(node);
            const int count = n.kind == NodeKind::Joint ? 2 : 3;
            for (int i = 0; i < count; ++i) {
                const EndRef e = n.ends[static_cast<size_t>(i)];
                if (e.segment == id && e.end == End::Finish) continue;
                auto c = m_track.segment(e.segment).curve.controlPoints();
                const int a = e.end == End::Start ? 0 : 3;
                const int b = e.end == End::Start ? 1 : 2;
                c[static_cast<size_t>(a)].y += dy;
                c[static_cast<size_t>(b)].y += dy;
                m_track.setSegmentCurve(e.segment, CubicCurve(c[0], c[1], c[2], c[3]));
            }
        }
    }
    ++m_trackVersion;
    afterTrackChange(anchors);
}

bool DemoSim::keepIfValid(std::size_t errorsBefore, const char* what,
                          const std::vector<std::vector<te::rail::TrackAnchor>>& anchors) {
    const auto errors = m_track.validate();
    if (errors.size() <= errorsBefore) {
        ++m_trackVersion;
        afterTrackChange(anchors);
        return true;
    }
    m_lastEditError = std::format("{}: geometry does not fit ({})", what, errors.back());
    auto track = te::rail::deserializeTrack(m_undo.back().track);
    m_undo.pop_back();
    if (track) m_track = std::move(track).value();
    ++m_trackVersion;
    afterTrackChange(anchors);
    return false;
}

void DemoSim::applyEdit(const CrossoverCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    const auto a = m_track.nearest(cmd.point, 0.5);
    const auto type = turnoutType(cmd.turnout);
    if (!a || !type) {
        m_lastEditError = !a ? "crossover: no track at the point" : "crossover: bad turnout";
        return;
    }
    const TrackSegment segA = m_track.segment(a->segment);
    const glm::dvec3 dir = segA.curve.tangent(a->s) * (cmd.reverse ? -1.0 : 1.0);
    const CrossoverPlan plan = planCrossover(segA.curve.position(a->s), dir, cmd.left ? cmd.spacing : -cmd.spacing, *type);
    if (!plan.valid) {
        m_lastEditError = std::string("crossover: ") + plan.problem;
        return;
    }
    auto b = m_track.nearest(plan.secondPoints, 0.3);
    bool curved = false;
    if (!b || b->segment == a->segment) {
        // On a curve the other track is not where a straight crossover would land: take the nearest point on
        // it and join the two turnouts with a fitted middle piece.
        const double along = glm::dot(plan.secondPoints - segA.curve.position(a->s), dir);
        const double sB = std::clamp(a->s + (cmd.reverse ? -along : along), 0.0, segA.curve.length());
        const glm::dvec3 tA = segA.curve.tangent(sB) * (cmd.reverse ? -1.0 : 1.0);
        const glm::dvec3 left(tA.z, 0.0, -tA.x);
        b = m_track.nearest(segA.curve.position(sB) + left * (cmd.left ? cmd.spacing : -cmd.spacing), 0.5);
        curved = true;
    }
    if (!b || b->segment == a->segment) {
        m_lastEditError = "crossover: no parallel track at the other turnout";
        return;
    }
    const double lenA = segA.curve.length(), lenB = m_track.segment(b->segment).curve.length();
    if (a->s < 2.0 || a->s > lenA - 2.0 || b->s < 2.0 || b->s > lenB - 2.0) {
        m_lastEditError = "crossover: a turnout too close to a segment end";
        return;
    }
    CubicCurve secondLeg = plan.second;
    std::vector<CubicCurve> middle;
    if (plan.middle) middle.push_back(*plan.middle);
    if (curved) {
        const CubicCurve& cb = m_track.segment(b->segment).curve;
        const glm::dvec3 pB = cb.position(b->s), tB = cb.tangent(b->s);
        const glm::dvec3 dirB = glm::dot(tB, plan.secondDir) < 0.0 ? -tB : tB;
        const glm::dvec3 pA = segA.curve.position(a->s);
        const glm::dvec3 toA = (pA - pB) - dirB * glm::dot(pA - pB, dirB);
        const CubicCurve legL = turnoutBranch(pB, dirB, true, *type), legR = turnoutBranch(pB, dirB, false, *type);
        secondLeg = glm::dot(legL.position(legL.length()) - pB, toA) > glm::dot(legR.position(legR.length()) - pB, toA) ? legL : legR;
        const double l1 = plan.first.length(), l2 = secondLeg.length();
        const CurvePlan join = planConnection(plan.first.position(l1), plan.first.tangent(l1), secondLeg.position(l2),
                                              -secondLeg.tangent(l2));
        if (!join.valid) {
            m_lastEditError = std::string("crossover on a curve: ") + (join.problem ? join.problem : "no fitting middle piece");
            return;
        }
        middle = join.pieces;
    }
    const std::size_t errorsBefore = m_track.validate().size();
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    const NodeId swA = m_track.insertSwitch(a->segment, a->s, cmd.reverse, plan.first);
    m_track.setSwitchNumber(swA, m_track.nextSwitchNumber());
    const SegmentId b1 = m_track.node(swA).ends[2].segment;
    const glm::dvec3 bPoint = curved ? m_track.segment(b->segment).curve.position(b->s) : plan.secondPoints;
    const auto b2hit = m_track.nearest(bPoint, 0.3);
    if (!b2hit) {
        restore(m_undo.back());
        m_undo.pop_back();
        m_lastEditError = "crossover: the other track moved";
        return;
    }
    const glm::dvec3 tB = m_track.segment(b2hit->segment).curve.tangent(b2hit->s);
    const NodeId swB = m_track.insertSwitch(b2hit->segment, b2hit->s, glm::dot(tB, plan.secondDir) < 0.0, secondLeg);
    m_track.setSwitchNumber(swB, m_track.nextSwitchNumber());
    const SegmentId b2 = m_track.node(swB).ends[2].segment;
    EndRef from{b1, End::Finish};
    for (const CubicCurve& piece : middle) {
        const SegmentId mid = m_track.addSegment(piece, segA.gauge);
        m_track.connect(from, {mid, End::Start});
        from = {mid, End::Finish};
    }
    m_track.connect(from, {b2, End::Finish});
    keepIfValid(errorsBefore, "crossover", anchors);
}

void DemoSim::applyEdit(const LadderCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    const auto a = m_track.nearest(cmd.point, 0.5);
    const auto type = turnoutType(cmd.turnout);
    if (!a || !type) {
        m_lastEditError = !a ? "ladder: no track at the point" : "ladder: bad turnout";
        return;
    }
    const TrackSegment segA = m_track.segment(a->segment);
    if (a->s < 2.0 || a->s > segA.curve.length() - 2.0) {
        m_lastEditError = "ladder: too close to a segment end";
        return;
    }
    const glm::dvec3 dir = segA.curve.tangent(a->s) * (cmd.reverse ? -1.0 : 1.0);
    const LadderPlan plan = planLadder(segA.curve.position(a->s), dir, cmd.left, cmd.count,
                                       std::clamp(cmd.spacing, 3.5, 30.0), std::clamp(cmd.length, 10.0, 2000.0), *type);
    if (!plan.valid) {
        m_lastEditError = std::string("ladder: ") + plan.problem;
        return;
    }
    const std::size_t errorsBefore = m_track.validate().size();
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    const double gauge = segA.gauge;
    const NodeId sw0 = m_track.insertSwitch(a->segment, a->s, cmd.reverse, plan.first);
    m_track.setSwitchNumber(sw0, m_track.nextSwitchNumber());
    const SegmentId first = m_track.node(sw0).ends[2].segment;
    const SegmentId diag = m_track.addSegment(plan.diagonal, gauge);
    m_track.connect({first, End::Finish}, {diag, End::Start});
    const SegmentId last = m_track.addSegment(plan.lastCurve, gauge);
    m_track.connect({diag, End::Finish}, {last, End::Start});
    const SegmentId lastTrack = m_track.addSegment(plan.tracks.back(), gauge);
    m_track.connect({last, End::Finish}, {lastTrack, End::Start});
    for (std::size_t k = plan.switchAt.size(); k-- > 0;) {
        const NodeId sw = m_track.insertSwitch(diag, plan.switchAt[k], false, plan.branches[k]);
        const SegmentId branch = m_track.node(sw).ends[2].segment;
        const SegmentId t = m_track.addSegment(plan.tracks[k], gauge);
        m_track.connect({branch, End::Finish}, {t, End::Start});
    }
    // Number the ladder's switches in order along the diagonal.
    TrackPosition p{first, 0.0, 1};
    for (int hops = 0; hops < 64; ++hops) {
        const auto ahead = m_track.nodeAhead(p, 5000.0, true);
        if (!ahead) break;
        const TrackNode& n = m_track.node(ahead->node);
        if (n.number == 0) m_track.setSwitchNumber(ahead->node, m_track.nextSwitchNumber());
        const EndRef straight = n.ends[1];
        p = {straight.segment, straight.end == End::Start ? 0.0 : m_track.segment(straight.segment).curve.length(),
             static_cast<te::i8>(straight.end == End::Start ? 1 : -1)};
    }
    keepIfValid(errorsBefore, "ladder", anchors);
}

void DemoSim::applyEdit(const SetTrackNumberCommand& cmd) {
    m_lastEditError.clear();
    const auto hit = m_track.nearest(cmd.point, 3.0);
    if (!hit) {
        m_lastEditError = "track number: no track at the point";
        return;
    }
    pushUndo();
    for (const te::rail::SegmentId id : m_track.trackRun(hit->segment)) m_track.setSegmentNumber(id, cmd.number);
    ++m_trackVersion;
}

void DemoSim::applyEdit(const SetSwitchNumberCommand& cmd) {
    m_lastEditError.clear();
    const auto node = switchNear(m_track, cmd.point, 3.0);
    if (!node) {
        m_lastEditError = "switch number: no switch at the point";
        return;
    }
    pushUndo();
    m_track.setSwitchNumber(*node, cmd.number);
    ++m_trackVersion;
}

void DemoSim::applyEdit(const BufferStopCommand& cmd) {
    m_lastEditError.clear();
    std::optional<te::rail::EndRef> best;
    double bestDist = 4.0;
    for (const te::rail::EndRef& e : m_track.freeEnds()) {
        const glm::dvec3 q = m_track.endPosition(e);
        const double d = std::hypot(q.x - cmd.point.x, q.z - cmd.point.z);
        if (d < bestDist) {
            bestDist = d;
            best = e;
        }
    }
    if (!best) {
        m_lastEditError = "buffer stop: no free track end at the point";
        return;
    }
    pushUndo();
    m_track.setBufferStop(*best, cmd.on);
    ++m_trackVersion;
}

void DemoSim::applyEdit(const MoveEndCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    std::vector<EndRef> ends;
    for (SegmentId i = 0; i < m_track.segments().size(); ++i) {
        for (const End e : {End::Start, End::Finish}) {
            const glm::dvec3 q = m_track.endPosition({i, e});
            if (std::hypot(q.x - cmd.from.x, q.z - cmd.from.z) <= 0.5) ends.push_back({i, e});
        }
    }
    if (ends.empty()) {
        m_lastEditError = "handle: no node or track end at the point";
        return;
    }
    const glm::dvec3 delta(cmd.to.x - cmd.from.x, 0.0, cmd.to.z - cmd.from.z);
    const std::size_t errorsBefore = m_track.validate().size();
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    for (const EndRef& e : ends) {
        auto c = m_track.segment(e.segment).curve.controlPoints();
        const std::size_t a = e.end == End::Start ? 0 : 3;
        const std::size_t b = e.end == End::Start ? 1 : 2;
        c[a] += delta;
        c[b] = c[a] + rotateFlat(c[b] + delta - c[a], cmd.angleDeg);
        const CubicCurve curve(c[0], c[1], c[2], c[3]);
        if (curve.length() < 1.0) {
            m_lastEditError = "handle: a segment would be shorter than 1 m";
            restore(m_undo.back());
            m_undo.pop_back();
            return;
        }
        m_track.setSegmentCurve(e.segment, curve);
    }
    keepIfValid(errorsBefore, "handle", anchors);
}

void DemoSim::applyEdit(const ReshapeSegmentCommand& cmd) {
    using namespace te::rail;
    m_lastEditError.clear();
    const auto hit = m_track.nearest(cmd.point, 3.0);
    if (!hit) {
        m_lastEditError = "reshape: no track at the point";
        return;
    }
    const TrackSegment seg = m_track.segment(hit->segment);
    const bool startFree = seg.nodes[0] == kInvalidId, finishFree = seg.nodes[1] == kInvalidId;
    if (!startFree && !finishFree) {
        m_lastEditError = "reshape: both ends are connected";
        return;
    }
    if (cmd.length < 1.0 || (cmd.radius > 0.0 && cmd.radius < kMinRadius)) {
        m_lastEditError = "reshape: length >= 1 m, radius 0 or >= 25 m";
        return;
    }
    const End fixed = startFree && !finishFree ? End::Finish : End::Start;
    const glm::dvec3 p0 = m_track.endPosition({hit->segment, fixed});
    const glm::dvec3 dir = -outwardDirection(seg, fixed);
    const glm::dvec3 target = endOfTrack(p0, dir, cmd.length, cmd.radius, fixed == End::Start ? cmd.left : !cmd.left);
    const CurvePlan plan = planTrack(p0, dir, target);
    if (!plan.valid || plan.pieces.size() != 1) {
        m_lastEditError = plan.valid ? "reshape: at most 90 degrees in one segment" : std::string("reshape: ") + plan.problem;
        return;
    }
    CubicCurve curve = plan.pieces.front();
    if (fixed == End::Finish) {
        const auto& c = curve.controlPoints();
        curve = CubicCurve(c[3], c[2], c[1], c[0]);
    }
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    m_track.setSegmentCurve(hit->segment, curve);
    ++m_trackVersion;
    afterTrackChange(anchors);
}

void DemoSim::applyPlatform(const AddPlatformCommand& cmd) {
    using namespace te::world;
    m_lastEditError.clear();
    PlatformPiece p{cmd.x0, cmd.z0, cmd.x1, cmd.z1, std::clamp(cmd.width, 1.0, 12.0), cmd.height};
    if (p.length() < kMinPlatformLength) {
        m_lastEditError = "platform: too short";
        return;
    }
    if (!platformClear(m_track, p)) {
        m_lastEditError = "platform: edge closer than 1.75 m to a track axis";
        return;
    }
    pushUndo();
    m_platforms.push_back(p);
    ++m_platformVersion;
}

void DemoSim::applyPlatform(const MovePlatformCommand& cmd) {
    using namespace te::world;
    m_lastEditError.clear();
    const int i = findPlatform(m_platforms, cmd.x, cmd.z);
    if (i < 0) {
        m_lastEditError = "platform: none at the point";
        return;
    }
    PlatformPiece p = m_platforms[static_cast<size_t>(i)];
    p.x0 += cmd.dx;
    p.x1 += cmd.dx;
    p.z0 += cmd.dz;
    p.z1 += cmd.dz;
    if (!platformClear(m_track, p)) {
        m_lastEditError = "platform: edge closer than 1.75 m to a track axis";
        return;
    }
    pushUndo();
    m_platforms[static_cast<size_t>(i)] = p;
    ++m_platformVersion;
}

void DemoSim::applyPlatform(const DeletePlatformCommand& cmd) {
    m_lastEditError.clear();
    const int i = te::world::findPlatform(m_platforms, cmd.x, cmd.z);
    if (i < 0) {
        m_lastEditError = "platform: none at the point";
        return;
    }
    pushUndo();
    m_platforms.erase(m_platforms.begin() + i);
    ++m_platformVersion;
}

void DemoSim::resetProps(std::vector<te::world::Prop> props) {
    m_props = std::move(props);
    ++m_propVersion;
}

void DemoSim::applyProp(const AddPropCommand& cmd) {
    m_lastEditError.clear();
    const std::string model(cmd.model.data(), strnlen(cmd.model.data(), cmd.model.size()));
    if (model.empty() || model.find_first_of("/\\. ") != std::string::npos) {
        m_lastEditError = "prop: bad model name";
        return;
    }
    pushUndo();
    m_props.push_back({model, cmd.x, cmd.z, cmd.yaw});
    ++m_propVersion;
}

void DemoSim::applyProp(const DeletePropCommand& cmd) {
    m_lastEditError.clear();
    std::size_t best = m_props.size();
    double bestDist = 1.5;
    for (std::size_t i = 0; i < m_props.size(); ++i) {
        const double d = std::hypot(m_props[i].x - cmd.x, m_props[i].z - cmd.z);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    if (best == m_props.size()) {
        m_lastEditError = "prop: none at the point";
        return;
    }
    pushUndo();
    m_props.erase(m_props.begin() + static_cast<std::ptrdiff_t>(best));
    ++m_propVersion;
}

void DemoSim::resetZones(std::vector<te::world::VegetationZone> zones) {
    m_zones = std::move(zones);
    ++m_zoneVersion;
}

int DemoSim::zoneAt(double x, double z) const {
    for (int i = static_cast<int>(m_zones.size()) - 1; i >= 0; --i) {
        if (te::world::pointInPolygon(m_zones[static_cast<std::size_t>(i)].points, x, z)) return i;
    }
    return -1;
}

void DemoSim::applyZone(const AddVegetationZoneCommand& cmd) {
    m_lastEditError.clear();
    if (cmd.count < 3 || cmd.count > kZoneMaxPoints || !(cmd.density >= 0.0 && cmd.density <= te::world::kMaxVegetationDensity)) {
        m_lastEditError = "zone: needs 3+ points and a density 0..400";
        return;
    }
    te::world::VegetationZone zone;
    zone.density = cmd.density;
    for (te::u32 i = 0; i < cmd.count; ++i) zone.points.push_back({cmd.points[i][0], cmd.points[i][1]});
    if (std::abs(te::world::polygonArea(zone.points)) < 1.0) {
        m_lastEditError = "zone: too small";
        return;
    }
    pushUndo();
    m_zones.push_back(std::move(zone));
    ++m_zoneVersion;
}

void DemoSim::applyZone(const DeleteVegetationZoneCommand& cmd) {
    m_lastEditError.clear();
    const int i = zoneAt(cmd.x, cmd.z);
    if (i < 0) {
        m_lastEditError = "zone: none at the point";
        return;
    }
    pushUndo();
    m_zones.erase(m_zones.begin() + i);
    ++m_zoneVersion;
}

void DemoSim::applyZone(const SetZoneDensityCommand& cmd) {
    m_lastEditError.clear();
    const int i = zoneAt(cmd.x, cmd.z);
    if (i < 0 || !(cmd.density >= 0.0 && cmd.density <= te::world::kMaxVegetationDensity)) {
        m_lastEditError = "zone: none at the point";
        return;
    }
    pushUndo();
    m_zones[static_cast<std::size_t>(i)].density = cmd.density;
    ++m_zoneVersion;
}

void DemoSim::resetObjects(std::vector<te::world::Road> roads, std::vector<te::world::Building> buildings,
                           std::vector<te::world::Tree> trees) {
    m_roads = std::move(roads);
    m_buildings = std::move(buildings);
    m_trees = std::move(trees);
    ++m_objectVersion;
}

void DemoSim::resetPaint(std::vector<te::world::PaintCell> paint) {
    m_paint = std::move(paint);
    ++m_paintVersion;
}

void DemoSim::applyPaint(const PaintStrokeCommand& cmd) {
    m_lastEditError.clear();
    if (cmd.count == 0 || cmd.count > kPaintStrokePoints || cmd.material > te::world::kPaintMaterials || !(cmd.radius > 0.f)) {
        m_lastEditError = "paint: bad stroke";
        return;
    }
    std::vector<te::world::Point2> pts;
    for (te::u32 i = 0; i < cmd.count; ++i) {
        if (!std::isfinite(cmd.points[i][0]) || !std::isfinite(cmd.points[i][1])) return;
        pts.push_back({cmd.points[i][0], cmd.points[i][1]});
    }
    std::vector<te::world::PaintCell> next = m_paint;
    if (te::world::paintStroke(next, pts, cmd.radius, cmd.material) == 0) return;
    pushUndo();
    m_paint = std::move(next);
    ++m_paintVersion;
}

void DemoSim::applyObject(const MoveObjectCommand& cmd) {
    using namespace te::world;
    m_lastEditError.clear();
    const ObjectPick pick = pickObject(m_roads, m_buildings, m_trees, cmd.x, cmd.z);
    if (pick.kind == ObjectKind::None || !std::isfinite(cmd.dx + cmd.dz + cmd.angleDeg)) {
        m_lastEditError = "object: none at the point";
        return;
    }
    pushUndo();
    if (pick.kind == ObjectKind::Tree) {
        m_trees[pick.index].x += cmd.dx;
        m_trees[pick.index].z += cmd.dz;
    } else if (pick.kind == ObjectKind::Building) {
        transformPoints(m_buildings[pick.index].points, cmd.dx, cmd.dz, cmd.angleDeg);
    } else {
        transformPoints(m_roads[pick.index].points, cmd.dx, cmd.dz, cmd.angleDeg);
    }
    ++m_objectVersion;
}

void DemoSim::applyObject(const DeleteObjectCommand& cmd) {
    using namespace te::world;
    m_lastEditError.clear();
    const ObjectPick pick = pickObject(m_roads, m_buildings, m_trees, cmd.x, cmd.z);
    if (pick.kind == ObjectKind::None) {
        m_lastEditError = "object: none at the point";
        return;
    }
    pushUndo();
    const auto at = static_cast<std::ptrdiff_t>(pick.index);
    if (pick.kind == ObjectKind::Tree) m_trees.erase(m_trees.begin() + at);
    else if (pick.kind == ObjectKind::Building) m_buildings.erase(m_buildings.begin() + at);
    else m_roads.erase(m_roads.begin() + at);
    ++m_objectVersion;
}

void DemoSim::resetFences(std::vector<te::world::Fence> fences) {
    m_fences = std::move(fences);
    ++m_fenceVersion;
}

void DemoSim::applyFence(const AddFenceCommand& cmd) {
    m_lastEditError.clear();
    if (cmd.count < 2 || cmd.count > kZoneMaxPoints || cmd.kind < 0 || cmd.kind >= te::world::kFenceKinds) {
        m_lastEditError = "fence: needs 2+ points and a known kind";
        return;
    }
    te::world::Fence f;
    f.kind = cmd.kind;
    for (te::u32 i = 0; i < cmd.count; ++i) {
        const te::world::Point2 p{cmd.points[i][0], cmd.points[i][1]};
        if (f.points.empty() || std::hypot(p.x - f.points.back().x, p.z - f.points.back().z) > 0.1) f.points.push_back(p);
    }
    if (f.points.size() < 2) {
        m_lastEditError = "fence: too short";
        return;
    }
    pushUndo();
    m_fences.push_back(std::move(f));
    ++m_fenceVersion;
}

void DemoSim::applyFence(const DeleteFenceCommand& cmd) {
    m_lastEditError.clear();
    std::size_t best = m_fences.size();
    double bestDist = 2.0;
    for (std::size_t i = 0; i < m_fences.size(); ++i) {
        const auto& pts = m_fences[i].points;
        for (std::size_t k = 0; k + 1 < pts.size(); ++k) {
            const glm::dvec2 a(pts[k].x, pts[k].z), b(pts[k + 1].x, pts[k + 1].z), q(cmd.x, cmd.z);
            const glm::dvec2 ab = b - a;
            const double len2 = glm::dot(ab, ab);
            const double t = len2 > 1e-12 ? std::clamp(glm::dot(q - a, ab) / len2, 0.0, 1.0) : 0.0;
            const double d = glm::length(q - (a + ab * t));
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
    }
    if (best == m_fences.size()) {
        m_lastEditError = "fence: none at the point";
        return;
    }
    pushUndo();
    m_fences.erase(m_fences.begin() + static_cast<std::ptrdiff_t>(best));
    ++m_fenceVersion;
}

void DemoSim::afterTrackChange(const std::vector<std::vector<te::rail::TrackAnchor>>& anchors) {
    // Ids may have changed: re-resolve every vehicle from its geometric anchor.
    m_trains.resolve(m_track, anchors);
    if (!hasVehicle() && !m_track.segments().empty()) {
        placeTrains({0, m_track.segment(0).curve.length() * 0.5, 1});
    }
}

} // namespace game
