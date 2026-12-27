#pragma once

// A train on the track graph: vehicles (each centred on a TrackPosition) joined by couplers,
// stepped with the chain solver. Forces: traction, brake, rolling/air/curve resistance, grade.

#include "te/dyn/chain.hpp"
#include "te/dyn/vehicle_def.hpp"
#include "te/rail/track_network.hpp"

#include <array>
#include <span>
#include <vector>

namespace te::dyn {

inline constexpr double kGravity = 9.81;

struct TrainControls {
    int notch = 0;   // -brakeNotches..notches of the driven loco (below 0 = independent brake)
    i8 reverser = 0; // +1 = forward (the way the driven loco faces), -1 = backward, 0 = neutral
    AirControls air; // driver's brake valve + independent brake
    bool sand = false; // sanding (held), on the driven loco if it has sand boxes
};

struct TrainVehicle {
    u32 id = 0;              // unique within a TrainSystem
    VehicleDef def;
    bool reversed = false;   // stands back to front (its cab 1 / front faces the train rear)
    rail::TrackPosition pos; // centre; direction points to the train front
    double v = 0.0;          // + = towards the train front [m/s]
    AirState air;            // pressures of this vehicle's brake equipment
    DieselState diesel;      // powertrain state (used when def.diesel.present)
    bool devicesBound = false; // def.devices resolved against the cab model
    std::array<float, 64> cabExtra{}; // generic cab controls of the vehicle model (Model785::cabControls), 0..1 or a lever position
    double brake = 0.0;      // brake cylinder / max, 0..1 (telemetry; force follows the cylinder)
    // End cocks of the brake pipe, in train order (front = towards the train front). An open cock
    // with no hose joined behind it vents the pipe (= emergency).
    bool cockFront = true, cockRear = true;
    bool handbrakeOn = false; // hand (parking) brake wound on
    double handbrake = 0.0;   // its current effect 0..1 (winding takes a few seconds)
    double tractiveForce = 0.0; // last tick [N] (telemetry)
    bool slipping = false;  // driven wheels spin: only sliding adhesion is transmitted
    bool antislip = false;  // anti-slip device on: the force is held at the grip instead of breaking away
    double forceLimit = 1.0; // share of the tractive force the current limiter allows (device "maxcurrent")
    double brakeScale = 1.0; // brake force factor of the selected brake profile (device "brakeprofile")
    bool radioOn = false;    // radio switched on (device "radio")
    bool radioStop = false;  // radio-stop tripped: emergency brake until the train stands
    double auxPower = 0.0;   // power taken from the engine by devices (train heating) [W]
    bool skidding = false;  // braked wheels locked (sliding): only sliding adhesion brakes
    // For render interpolation between ticks.
    rail::TrackPosition previous;
    double lastMove = 0.0;
};

struct Train {
    std::vector<TrainVehicle> vehicles; // [0] = front
    std::vector<ChainLink> links;       // links[i] joins vehicles i and i + 1
    TrainControls controls;
    u32 cab = 0;          // vehicle id of the occupied cab (0 = nobody drives: no traction, no brake valve)
    bool blocked = false; // a vehicle hit an open track end this tick

    [[nodiscard]] double mass() const noexcept;
    [[nodiscard]] double speed() const noexcept; // mass-weighted, + towards the front
    [[nodiscard]] double length() const noexcept;
    [[nodiscard]] int maxNotch() const noexcept;
};

struct TrainEvents {
    std::vector<rail::NodeId> runThrough; // switches forced over by the wheels this tick
    struct Impact {
        u32 a = 0, b = 0;   // vehicle ids that met (buffers)
        double speed = 0.0; // closing speed [m/s]
    };
    std::vector<Impact> impacts; // trains that ran into each other
};

// Reused memory for stepping (one per thread).
struct TrainScratch {
    std::vector<ChainBody> bodies;
    std::vector<double> solver;
    std::vector<rail::NodeCrossing> crossings;
    std::vector<double> moved;
    std::vector<AirVehicle> air;
    std::vector<double> airSolver;
};

// Vehicle 0 centred at `front` (its direction = train front), the others behind it with buffers
// touching, brake system charged and released, the first powered vehicle as the cab (ids 1..n).
// Vehicles that do not fit on the track are left out.
[[nodiscard]] Train placeTrain(const rail::TrackNetwork& track, const rail::TrackPosition& front,
                               std::span<const VehicleDef> defs);

// One fixed tick. Trailing through points set against the train forces them over (run-through).
// railAdhesion scales every vehicle's dry adhesion (1 dry, ~0.6 wet, ~0.3 leaves on the rail).
void stepTrain(Train& train, rail::TrackNetwork& track, double dt, TrainScratch& scratch,
               TrainEvents* events = nullptr, double railAdhesion = 1.0);

// True if `node` lies under the train or within `clearance` of either end of any vehicle.
[[nodiscard]] bool trainOccupies(const Train& train, const rail::TrackNetwork& track, rail::NodeId node,
                                 double clearance = 2.0);

// Vehicle position between the previous and the current tick (alpha 0..1).
[[nodiscard]] rail::TrackPosition interpolatedPosition(const rail::TrackNetwork& track, const TrainVehicle& v,
                                                       double alpha);

// Keeping a train through track edits that renumber ids: anchor before, resolve after.
// Vehicles whose track disappeared are re-placed next to a surviving neighbour or dropped.
[[nodiscard]] std::vector<rail::TrackAnchor> anchorTrain(const Train& train, const rail::TrackNetwork& track);
void resolveTrain(Train& train, const rail::TrackNetwork& track, std::span<const rail::TrackAnchor> anchors);

// Curve radius at a position (estimated over +-1 m); 0 = straight.
[[nodiscard]] double curveRadius(const rail::TrackNetwork& track, const rail::TrackPosition& pos);

} // namespace te::dyn
