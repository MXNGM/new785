#pragma once

// All trains of the world. Trains that run into each other touch with their buffers and become
// one train internally (with an uncoupled link), so contact is solved by the same implicit chain
// solver: no separate collision response. Coupling turns such a link into a coupled one;
// uncoupling a link lets the parts separate into two trains again.

#include "te/dyn/train.hpp"

#include <span>
#include <vector>

namespace te::dyn {

// Who drives what: the vehicle (loco) whose cab is occupied, and its controls.
struct Driver {
    u32 vehicle = 0;
    TrainControls controls;
};

class TrainSystem {
public:
    // Adds a train; its vehicles get system-wide ids (returned: id of its vehicle 0).
    u32 add(Train train);
    void clear() { m_trains.clear(); }

    // One tick: drivers' controls applied, all trains stepped, contacts merged, opened gaps split.
    void step(rail::TrackNetwork& track, double dt, std::span<const Driver> drivers, TrainEvents* events = nullptr);

    // Rail condition for every train: 1 dry, ~0.6 wet, ~0.3 leaves (scales the dry adhesion).
    void setRailAdhesion(double factor) noexcept { m_railAdhesion = factor; }
    [[nodiscard]] double railAdhesion() const noexcept { return m_railAdhesion; }

    // Couples (only when the buffers touch) or uncouples the link behind `vehicle` (towards the
    // rear of its current train). Returns false if not possible.
    bool setCoupled(u32 vehicle, bool coupled);
    // Brake hoses of the same link (joining needs the coupler coupled). Parting vehicles with the
    // hoses still joined tears them off.
    bool setHoses(u32 vehicle, bool joined);
    // End cock of `vehicle` at its train-front (rear = false) or train-rear side.
    bool setCock(u32 vehicle, bool rear, bool open);
    bool setHandbrake(u32 vehicle, bool on);

    [[nodiscard]] std::vector<Train>& trains() noexcept { return m_trains; }
    [[nodiscard]] const std::vector<Train>& trains() const noexcept { return m_trains; }
    [[nodiscard]] Train* findTrain(u32 vehicle) noexcept;
    [[nodiscard]] const Train* findTrain(u32 vehicle) const noexcept;
    [[nodiscard]] const TrainVehicle* findVehicle(u32 vehicle) const noexcept;
    [[nodiscard]] TrainVehicle* findVehicleMut(u32 vehicle) noexcept;
    [[nodiscard]] bool occupies(const rail::TrackNetwork& track, rail::NodeId node) const;

    // Track edits: anchor every vehicle before, resolve after (trains may lose vehicles or vanish).
    [[nodiscard]] std::vector<std::vector<rail::TrackAnchor>> anchor(const rail::TrackNetwork& track) const;
    void resolve(const rail::TrackNetwork& track, const std::vector<std::vector<rail::TrackAnchor>>& anchors);

private:
    double m_railAdhesion = 1.0;
    void mergeContacts(const rail::TrackNetwork& track, TrainEvents* events);
    void splitOpenLinks();
    ChainLink* linkBehind(u32 vehicle);

    std::vector<Train> m_trains;
    u32 m_nextId = 1;
    TrainScratch m_scratch;
};

} // namespace te::dyn
