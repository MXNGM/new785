#include "demo_sim.hpp"

#include "te/core/log.hpp"
#include "te/core/profiler.hpp"
#include "te/dyn/vehicle_io.hpp"
#include "te/rail/curve_builders.hpp"
#include "te/rail/supported_gauges.hpp"
#include "te/rail/track_io.hpp"

#include <algorithm>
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
} // namespace

DemoSim::DemoSim() {
    for (auto& [stem, def] : te::dyn::builtinVehicles()) {
        if (te::rail::isSupportedGauge(def.gauge)) m_vehicles[stem] = def;
    }
    placeTrains(buildDemoTrack(m_track));
}

void DemoSim::setVehicles(const std::vector<std::pair<std::string, te::dyn::VehicleDef>>& defs) {
    for (const auto& [stem, def] : defs) {
        if (te::rail::isSupportedGauge(def.gauge)) m_vehicles[stem] = def;
    }
    if (!m_track.segments().empty()) placeTrains(m_start);
}

const te::dyn::VehicleDef& DemoSim::vehicle(const std::string& stem) const {
    const auto it = m_vehicles.find(stem);
    TE_ASSERT(it != m_vehicles.end());
    return it->second;
}

void DemoSim::resetTrack(te::rail::TrackNetwork track, std::optional<te::rail::TrackPosition> start) {
    m_track = std::move(track);
    m_undo.clear();
    m_redo.clear();
    ++m_trackVersion;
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
    const bool standard = m_track.segment(front.segment).gauge > 1.2;
    if (!te::rail::isSupportedGauge(m_track.segment(front.segment).gauge)) {
        m_trains.clear();
        return;
    }
    auto wagon = [&](bool loaded) {
        return vehicle(std::string(standard ? "wagon1435_" : "wagon785_") + (loaded ? "loaded" : "empty"));
    };
    std::vector<VehicleDef> defs{vehicle(standard ? "sm42" : m_narrowLoco)};
    // A loco with no brake pipe valve (WLs150: independent brake only) hauls wagons with hand brakes
    // only, so their distributors are taken out (an unfed pipe would apply them).
    const bool noPipe = defs.front().air.driverValve == DriverValve::None;
    for (int i = 0; i < 4; ++i) {
        defs.push_back(wagon(i < 2));
        if (noPipe) defs.back().air.distributor = Distributor::None;
    }
    m_trains.clear();
    m_driver.vehicle = m_trains.add(te::dyn::placeTrain(m_track, front, defs));
    m_driver.controls.notch = 0;

    std::vector<VehicleDef> cut;
    for (int i = 0; i < 3; ++i) cut.push_back(wagon(i == 1));
    const auto ahead = m_track.advance(front, 120.0);
    if (!ahead.blocked) {
        Train parked = te::dyn::placeTrain(m_track, ahead.position, cut);
        if (parked.vehicles.size() == cut.size()) {
            // Parked properly: hand brake wound on the middle wagon.
            parked.vehicles[1].handbrakeOn = true;
            parked.vehicles[1].handbrake = 1.0;
            m_trains.add(std::move(parked));
        }
    }
}

void DemoSim::tick(double dt, CommandQueue& commands) {
    TE_PROFILE_ZONE();
    ++m_tick;
    commands.consume(m_tick, [this](const CommandQueue::Entry& e) {
        std::visit(
            [this](const auto& cmd) {
                using T = std::decay_t<decltype(cmd)>;
                if constexpr (std::is_same_v<T, SetThrottleCommand>) {
                    const te::dyn::TrainVehicle* cab = m_trains.findVehicle(m_driver.vehicle);
                    m_driver.controls.notch = std::clamp<int>(cmd.notch, 0, cab ? cab->def.notches : 0);
                } else if constexpr (std::is_same_v<T, SetBrakeValveCommand>) {
                    m_driver.controls.air.valve = static_cast<te::dyn::ValvePosition>(
                        std::min<int>(cmd.position, static_cast<int>(te::dyn::ValvePosition::Emergency)));
                    m_driver.controls.air.service = std::min<int>(cmd.service, 100) / 100.0;
                } else if constexpr (std::is_same_v<T, SetIndependentBrakeCommand>) {
                    m_driver.controls.air.independent = std::min<int>(cmd.percent, 100) / 100.0;
                } else if constexpr (std::is_same_v<T, SetReleaserCommand>) {
                    m_driver.controls.air.releaser = cmd.held;
                } else if constexpr (std::is_same_v<T, SetSandCommand>) {
                    m_driver.controls.sand = cmd.held;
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
                        case LocoSwitch::Battery: d.batteryOn = cmd.on; break;
                        case LocoSwitch::FuelPump: d.fuelPumpOn = cmd.on; break;
                        case LocoSwitch::OilPump: d.oilPumpOn = cmd.on; break;
                        case LocoSwitch::Starter: d.starterHeld = cmd.on; break;
                        case LocoSwitch::Stop: d.stopHeld = cmd.on; break;
                        }
                    }
                } else if constexpr (std::is_same_v<T, AutostartCommand>) {
                    te::dyn::TrainVehicle* v = m_trains.findVehicleMut(cmd.vehicle);
                    if (v && v->def.diesel.present) te::dyn::startDieselInstantly(v->def.diesel, v->diesel);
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
                        m_redo.push_back(te::rail::serializeTrack(m_track));
                        restore(m_undo.back());
                        m_undo.pop_back();
                    }
                } else if constexpr (std::is_same_v<T, EditRedoCommand>) {
                    if (!m_redo.empty()) {
                        m_undo.push_back(te::rail::serializeTrack(m_track));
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

void DemoSim::pushUndo() {
    m_undo.push_back(te::rail::serializeTrack(m_track));
    if (m_undo.size() > kMaxUndo) m_undo.pop_front();
    m_redo.clear();
}

void DemoSim::restore(const std::vector<te::u8>& snapshot) {
    const auto anchors = m_trains.anchor(m_track);
    auto track = te::rail::deserializeTrack(snapshot);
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
    const auto anchors = m_trains.anchor(m_track);
    pushUndo();
    const glm::dvec3 p = seg.curve.position(hit->s);
    const glm::dvec3 dir = seg.curve.tangent(hit->s) * (cmd.reverse ? -1.0 : 1.0);
    const te::u16 number = m_track.nextSwitchNumber();
    const NodeId sw =
        m_track.insertSwitch(hit->segment, hit->s, cmd.reverse, turnoutBranch(p, dir, cmd.left, standardTurnout(seg.gauge)));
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

void DemoSim::afterTrackChange(const std::vector<std::vector<te::rail::TrackAnchor>>& anchors) {
    // Ids may have changed: re-resolve every vehicle from its geometric anchor.
    m_trains.resolve(m_track, anchors);
    if (!hasVehicle() && !m_track.segments().empty()) {
        placeTrains({0, m_track.segment(0).curve.length() * 0.5, 1});
    }
}

} // namespace game
