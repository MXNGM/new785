#include "te/dyn/train_system.hpp"

#include "te/core/profiler.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace te::dyn {
namespace {
constexpr double kContactSearch = 30.0; // world distance prefilter for train ends [m]
constexpr double kSearchBack = 2.0;     // start the along-track search this far inside the train
constexpr double kSplitGap = 0.05;      // an uncoupled link this open separates the trains [m]
constexpr double kCoupleTolerance = 0.05;

void flip(TrainVehicle& v) {
    v.pos.direction = static_cast<i8>(-v.pos.direction);
    v.previous.direction = static_cast<i8>(-v.previous.direction);
    v.v = -v.v;
    v.lastMove = -v.lastMove;
    v.reversed = !v.reversed;
    std::swap(v.cockFront, v.cockRear);
}

void reverseTrain(Train& t) {
    std::reverse(t.vehicles.begin(), t.vehicles.end());
    std::reverse(t.links.begin(), t.links.end());
    for (TrainVehicle& v : t.vehicles) flip(v);
}

// Outward-facing position of a train end (at the buffer face).
rail::TrackPosition endFace(const rail::TrackNetwork& track, const Train& t, bool front, double inset) {
    const TrainVehicle& v = front ? t.vehicles.front() : t.vehicles.back();
    rail::TrackPosition p = v.pos;
    if (!front) p.direction = static_cast<i8>(-p.direction);
    return track.advance(p, v.def.length * 0.5 - inset).position;
}
} // namespace

u32 TrainSystem::add(Train train) {
    const u32 oldCab = train.cab;
    u32 first = 0;
    for (TrainVehicle& v : train.vehicles) {
        const u32 old = v.id;
        v.id = m_nextId++;
        if (first == 0) first = v.id;
        if (old == oldCab && oldCab != 0) train.cab = v.id;
    }
    m_trains.push_back(std::move(train));
    return first;
}

Train* TrainSystem::findTrain(u32 vehicle) noexcept {
    for (Train& t : m_trains) {
        for (const TrainVehicle& v : t.vehicles) {
            if (v.id == vehicle) return &t;
        }
    }
    return nullptr;
}
const Train* TrainSystem::findTrain(u32 vehicle) const noexcept {
    return const_cast<TrainSystem*>(this)->findTrain(vehicle);
}
TrainVehicle* TrainSystem::findVehicleMut(u32 vehicle) noexcept {
    return const_cast<TrainVehicle*>(static_cast<const TrainSystem*>(this)->findVehicle(vehicle));
}
const TrainVehicle* TrainSystem::findVehicle(u32 vehicle) const noexcept {
    for (const Train& t : m_trains) {
        for (const TrainVehicle& v : t.vehicles) {
            if (v.id == vehicle) return &v;
        }
    }
    return nullptr;
}

bool TrainSystem::occupies(const rail::TrackNetwork& track, rail::NodeId node) const {
    for (const Train& t : m_trains) {
        if (trainOccupies(t, track, node)) return true;
    }
    return false;
}

void TrainSystem::step(rail::TrackNetwork& track, double dt, std::span<const Driver> drivers, TrainEvents* events) {
    TE_PROFILE_ZONE();
    for (Train& t : m_trains) {
        t.cab = 0;
        t.controls = {};
        for (const Driver& d : drivers) {
            const bool inside = std::any_of(t.vehicles.begin(), t.vehicles.end(),
                                            [&](const TrainVehicle& v) { return v.id == d.vehicle; });
            if (inside) {
                t.cab = d.vehicle;
                t.controls = d.controls;
                break;
            }
        }
        stepTrain(t, track, dt, m_scratch, events, m_railAdhesion);
    }
    mergeContacts(track, events);
    splitOpenLinks();
}

void TrainSystem::mergeContacts(const rail::TrackNetwork& track, TrainEvents* events) {
    for (bool merged = true; merged;) {
        merged = false;
        for (std::size_t a = 0; a < m_trains.size() && !merged; ++a) {
            for (std::size_t b = 0; b < m_trains.size() && !merged; ++b) {
                if (a == b || m_trains[a].vehicles.empty() || m_trains[b].vehicles.empty()) continue;
                for (const bool aFront : {true, false}) {
                    if (merged) break;
                    if (m_trains[a].vehicles.empty() || m_trains[b].vehicles.empty()) break;
                    const rail::TrackPosition from = endFace(track, m_trains[a], aFront, kSearchBack);
                    const glm::dvec3 fromWorld = track.worldPosition(from);
                    // The nearer end of b along the track is the one that can touch.
                    std::optional<double> best;
                    bool bFront = true;
                    for (const bool end : {true, false}) {
                        const rail::TrackPosition target = endFace(track, m_trains[b], end, 0.0);
                        if (glm::length(track.worldPosition(target) - fromWorld) > kContactSearch) continue;
                        const auto dist = track.distanceTo(from, target, kSearchBack + 0.5);
                        if (dist && (!best || *dist < *best)) {
                            best = dist;
                            bFront = end;
                        }
                    }
                    if (!best || *best - kSearchBack > 0.0) continue;
                    const double gap = *best - kSearchBack;
                    {
                        // Order: [a ... ][b ...] when a's rear touches; [b ...][a ...] when a's front.
                        Train ta = std::move(m_trains[a]);
                        Train tb = std::move(m_trains[b]);
                        // b must face the same way as a: its touching end must be the one next to a.
                        if (aFront == bFront) reverseTrain(tb);
                        ChainLink link;
                        link.coupled = false;
                        link.hoses = false;
                        link.gap = gap;
                        Train merged_;
                        Train& head = aFront ? tb : ta;
                        Train& tail = aFront ? ta : tb;
                        link.def = combineCouplers(head.vehicles.back().def.coupler, tail.vehicles.front().def.coupler);
                        if (events) {
                            events->impacts.push_back({head.vehicles.back().id, tail.vehicles.front().id,
                                                       tail.vehicles.front().v - head.vehicles.back().v});
                        }
                        merged_.vehicles = std::move(head.vehicles);
                        merged_.links = std::move(head.links);
                        merged_.links.push_back(link);
                        for (auto& v : tail.vehicles) merged_.vehicles.push_back(std::move(v));
                        for (auto& l : tail.links) merged_.links.push_back(l);
                        merged_.cab = ta.cab != 0 ? ta.cab : tb.cab;
                        merged_.controls = ta.cab != 0 ? ta.controls : tb.controls;
                        const std::size_t hi = std::max(a, b), lo = std::min(a, b);
                        m_trains.erase(m_trains.begin() + static_cast<std::ptrdiff_t>(hi));
                        m_trains[lo] = std::move(merged_);
                        merged = true;
                    }
                }
            }
        }
    }
}

void TrainSystem::splitOpenLinks() {
    for (std::size_t t = 0; t < m_trains.size(); ++t) {
        Train& train = m_trains[t];
        for (std::size_t j = 0; j < train.links.size(); ++j) {
            if (train.links[j].coupled || train.links[j].gap <= kSplitGap) continue;
            Train rear;
            rear.vehicles.assign(std::make_move_iterator(train.vehicles.begin() + static_cast<std::ptrdiff_t>(j + 1)),
                                 std::make_move_iterator(train.vehicles.end()));
            rear.links.assign(train.links.begin() + static_cast<std::ptrdiff_t>(j + 1), train.links.end());
            train.vehicles.resize(j + 1);
            train.links.resize(j);
            m_trains.push_back(std::move(rear)); // checked later in this loop
            break;
        }
    }
}

ChainLink* TrainSystem::linkBehind(u32 vehicle) {
    Train* t = findTrain(vehicle);
    if (!t) return nullptr;
    for (std::size_t i = 0; i + 1 < t->vehicles.size(); ++i) {
        if (t->vehicles[i].id == vehicle) return &t->links[i];
    }
    return nullptr;
}

bool TrainSystem::setCoupled(u32 vehicle, bool coupled) {
    ChainLink* link = linkBehind(vehicle);
    if (!link) return false;
    if (coupled && link->gap > link->def.slack + kCoupleTolerance) return false;
    link->coupled = coupled; // hoses left joined are torn off when the vehicles part
    return true;
}

bool TrainSystem::setHoses(u32 vehicle, bool joined) {
    ChainLink* link = linkBehind(vehicle);
    if (!link || (joined && !link->coupled)) return false;
    link->hoses = joined;
    return true;
}

bool TrainSystem::setCock(u32 vehicle, bool rear, bool open) {
    for (Train& t : m_trains) {
        for (TrainVehicle& v : t.vehicles) {
            if (v.id != vehicle) continue;
            (rear ? v.cockRear : v.cockFront) = open;
            return true;
        }
    }
    return false;
}

bool TrainSystem::setHandbrake(u32 vehicle, bool on) {
    for (Train& t : m_trains) {
        for (TrainVehicle& v : t.vehicles) {
            if (v.id != vehicle || v.def.handBrakeForce <= 0.0) continue;
            v.handbrakeOn = on;
            return true;
        }
    }
    return false;
}

std::vector<std::vector<rail::TrackAnchor>> TrainSystem::anchor(const rail::TrackNetwork& track) const {
    std::vector<std::vector<rail::TrackAnchor>> out;
    for (const Train& t : m_trains) out.push_back(anchorTrain(t, track));
    return out;
}

void TrainSystem::resolve(const rail::TrackNetwork& track, const std::vector<std::vector<rail::TrackAnchor>>& anchors) {
    for (std::size_t i = 0; i < m_trains.size() && i < anchors.size(); ++i) resolveTrain(m_trains[i], track, anchors[i]);
    std::erase_if(m_trains, [](const Train& t) { return t.vehicles.empty(); });
}

} // namespace te::dyn
