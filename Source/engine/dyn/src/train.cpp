#include "te/dyn/train.hpp"

#include "te/core/profiler.hpp"

#include <algorithm>
#include <cmath>

namespace te::dyn {

namespace {
// Cab devices of a diesel vehicle: on = control set (a missing control counts as on) and the needs met; the lamp follows.
void stepDevices(TrainVehicle& veh, bool hasTrain) {
    bool anyBlower = false, anyOn = false;
    veh.antislip = false;
    veh.forceLimit = 1.0;
    veh.brakeScale = 1.0;
    veh.auxPower = 0.0;
    veh.radioOn = false;
    bool stopPressed = false, blowersOff = false;
    for (const DeviceDef& dev : veh.def.devices) {
        const bool powered = (!dev.needsBattery || veh.diesel.batteryOn) && (!dev.needsRunning || veh.diesel.running) &&
                             veh.diesel.rpm >= dev.minRpm;
        const bool switched = dev.controlIndex < 0 || veh.cabExtra[static_cast<std::size_t>(dev.controlIndex)] > 0.5f;
        const bool on = powered && switched;
        if (dev.lampIndex >= 0) veh.cabExtra[static_cast<std::size_t>(dev.lampIndex)] = on ? 1.f : 0.f;
        if (dev.type == "blower") {
            anyBlower = true;
            anyOn = anyOn || on;
        } else if (on && dev.type == "antislip") {
            veh.antislip = true;
        } else if (on && dev.type == "maxcurrent") {
            veh.forceLimit = std::min(veh.forceLimit, dev.scale);
        } else if (on && dev.type == "brakeprofile") {
            veh.brakeScale = dev.scale;
        } else if (on && dev.type == "blowersoff") {
            blowersOff = true;
        } else if (on && dev.type == "radio") {
            veh.radioOn = true;
        } else if (on && dev.type == "radiostop") {
            stopPressed = true;
        } else if (on && dev.type == "heating" && hasTrain) {
            veh.auxPower += dev.powerKw * 1000.0; // ASSUMPTION: the full rated power while any vehicle is coupled
        }
    }
    if (blowersOff) {
        for (const DeviceDef& dev : veh.def.devices) {
            if (dev.type == "blower" && dev.controlIndex >= 0) veh.cabExtra[static_cast<std::size_t>(dev.controlIndex)] = 0.f;
        }
        anyOn = false;
    }
    veh.diesel.motorBlowers = !anyBlower || anyOn;
    if (stopPressed && veh.radioOn) veh.radioStop = true;
    else if (!stopPressed && std::abs(veh.v) < 0.3) veh.radioStop = false;
}
} // namespace
namespace {
constexpr double kAirDensity = 1.2;
constexpr double kHandbrakeTime = 8.0;       // winding a hand brake fully on / off [s]
constexpr double kTrailingDragShare = 0.15; // trailing vehicles see a fraction of the lead's drag
constexpr double kSlideShare = 0.7;  // sliding / static adhesion (spinning or locked wheels)
constexpr double kSandGain = 1.25;   // sanding raises adhesion (but not above dry rail)
constexpr double kSkidSpeed = 0.3;   // below this locked wheels stop sliding [m/s]

double tractiveEffort(const VehicleDef& d, double n, double speed, double powerCap = 1.0, double auxPower = 0.0) {
    if (!d.powered() || n <= 0.0) return 0.0;
    const double v = std::abs(speed);
    const double floor = d.diesel.hyperbolaSpeed > 0.0 ? d.diesel.hyperbolaSpeed : 0.1;
    const double power = std::max(0.0, d.maxPower - auxPower);
    double f = std::min(d.maxTractiveForce * n, power * std::min(n, powerCap) / std::max(v, floor));
    if (d.maxSpeed > 0.0) f *= std::clamp((d.maxSpeed - v) / (0.1 * d.maxSpeed), 0.0, 1.0);
    return std::min(f, d.adhesion * d.adhesionMass * kGravity); // rated limit; the rail may give less
}

// Specific curve resistance [N/kN] (Röckl-type formulas).
double curveResistance(double radius, double gauge) {
    if (radius <= 0.0 || radius > 3000.0) return 0.0;
    if (gauge > 1.2) return radius >= 300.0 ? 650.0 / (radius - 55.0) : 500.0 / std::max(radius - 30.0, 10.0);
    return 400.0 / std::max(radius - 20.0, 5.0);
}

} // namespace

double Train::mass() const noexcept {
    double m = 0.0;
    for (const TrainVehicle& v : vehicles) m += v.def.mass;
    return m;
}

double Train::speed() const noexcept {
    double p = 0.0, m = 0.0;
    for (const TrainVehicle& v : vehicles) {
        p += v.def.mass * v.v;
        m += v.def.mass;
    }
    return m > 0.0 ? p / m : 0.0;
}

double Train::length() const noexcept {
    double l = 0.0;
    for (const TrainVehicle& v : vehicles) l += v.def.length;
    for (const ChainLink& k : links) l += k.gap;
    return l;
}

int Train::maxNotch() const noexcept {
    int n = 0;
    for (const TrainVehicle& v : vehicles) n = std::max(n, v.def.powered() ? v.def.notches : 0);
    return n;
}

Train placeTrain(const rail::TrackNetwork& track, const rail::TrackPosition& front, std::span<const VehicleDef> defs) {
    Train train;
    if (defs.empty() || front.segment >= track.segments().size()) return train;
    rail::TrackPosition pos = front;
    for (std::size_t i = 0; i < defs.size(); ++i) {
        if (i > 0) {
            const auto r = track.advance(pos, -(defs[i - 1].length + defs[i].length) * 0.5);
            if (r.blocked) break;
            pos = r.position;
            ChainLink link;
            link.def = combineCouplers(defs[i - 1].coupler, defs[i].coupler);
            train.links.push_back(link);
        }
        TrainVehicle v;
        v.id = static_cast<u32>(i + 1); // provisional; a TrainSystem renumbers
        v.def = defs[i];
        if (train.cab == 0 && defs[i].powered()) train.cab = v.id;
        v.pos = pos;
        v.previous = pos;
        v.air = chargedAir(defs[i].air);
        v.diesel = initialDieselState(defs[i].diesel);
        train.vehicles.push_back(std::move(v));
    }
    // End cocks closed at both train ends, all hoses joined inside.
    if (!train.vehicles.empty()) {
        train.vehicles.front().cockFront = false;
        train.vehicles.back().cockRear = false;
    }
    return train;
}

double curveRadius(const rail::TrackNetwork& track, const rail::TrackPosition& pos) {
    const rail::CubicCurve& c = track.segment(pos.segment).curve;
    if (c.isStraight()) return 0.0;
    const double s0 = std::max(0.0, pos.s - 1.0), s1 = std::min(c.length(), pos.s + 1.0);
    const glm::dvec3 t0 = c.tangent(s0), t1 = c.tangent(s1);
    const double angle = std::abs(std::atan2(t0.x * t1.z - t0.z * t1.x, t0.x * t1.x + t0.z * t1.z));
    return angle < 1e-6 ? 0.0 : (s1 - s0) / angle;
}

void stepTrain(Train& train, rail::TrackNetwork& track, double dt, TrainScratch& scratch, TrainEvents* events,
               double railAdhesion) {
    TE_PROFILE_ZONE();
    const std::size_t n = train.vehicles.size();
    train.blocked = false;
    if (n == 0) return;
    const double trainSpeed = train.speed();
    const std::size_t lead = trainSpeed >= 0.0 ? 0 : n - 1;

    // Pneumatics first: the brake force of this tick follows the cylinder pressures.
    scratch.air.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        TrainVehicle& veh = train.vehicles[i];
        veh.air.compressorFactor =
            veh.def.diesel.present ? (veh.diesel.running ? std::min(1.0, veh.diesel.rpm / veh.def.diesel.maxRpm) : 0.0) : 1.0;
        const bool hoseBehind = i + 1 < n && train.links[i].hoses;
        const bool hoseAhead = i > 0 && train.links[i - 1].hoses;
        AirVehicle& a = scratch.air[i];
        a = {&veh.def.air, &veh.air, veh.def.length,
             hoseBehind && veh.cockRear && train.vehicles[i + 1].cockFront, veh.id == train.cab && train.cab != 0};
        a.ventFront = veh.cockFront && !hoseAhead;
        a.ventRear = veh.cockRear && !hoseBehind;
    }
    AirControls airControls = train.controls.air;
    for (const TrainVehicle& veh : train.vehicles) {
        if ((veh.id == train.cab && veh.diesel.vigilanceTripped) || veh.radioStop) airControls.valve = ValvePosition::Emergency;
    }
    stepAirBrakes(scratch.air, airControls, dt, scratch.airSolver);

    scratch.bodies.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        TrainVehicle& veh = train.vehicles[i];
        const VehicleDef& d = veh.def;
        veh.brake = d.air.maxCylinder > 0.0 ? std::clamp(veh.air.brakeCylinder() / d.air.maxCylinder, 0.0, 1.0) : 0.0;
        // Hand brake: wound on / off over kHandbrakeTime, acts besides the air brake.
        const double hbStep = dt / kHandbrakeTime;
        veh.handbrake = veh.handbrakeOn ? std::min(1.0, veh.handbrake + hbStep) : std::max(0.0, veh.handbrake - hbStep);

        const glm::dvec3 t = track.facing(veh.pos);
        const bool driven = veh.id == train.cab && train.cab != 0;
        // Adhesion the rail gives this vehicle now; sand helps the driven loco up to dry rail.
        const bool sanding = driven && train.controls.sand && d.sander;
        const double mu = d.adhesion * std::min(1.0, railAdhesion * (sanding ? kSandGain : 1.0));
        double notchFrac = 0.0;
        if (driven && d.notches > 0) notchFrac = std::clamp(train.controls.notch, 0, d.notches) / static_cast<double>(d.notches);
        if (d.diesel.present) {
            stepDevices(veh, train.vehicles.size() > 1);
            const double forceShare = d.maxTractiveForce > 0.0 ? std::abs(veh.tractiveForce) / d.maxTractiveForce : 0.0;
            const double powerShare = d.maxPower > 0.0 ? std::abs(veh.tractiveForce * veh.v) / d.maxPower : 0.0;
            notchFrac = stepDiesel(d.diesel, veh.diesel, notchFrac, veh.v, forceShare, powerShare, dt);
        }
        double demand = driven ? train.controls.reverser * (veh.reversed ? -1.0 : 1.0) * veh.forceLimit *
                                     tractiveEffort(d, notchFrac, veh.v, d.diesel.present ? veh.diesel.powerCap : 1.0, veh.auxPower)
                               : 0.0;
        // Wheel slip: past the grip the wheels spin and only sliding adhesion pulls; they grip again
        // once the driver eases the controller below it.
        const double grip = mu * d.adhesionMass * kGravity;
        if (veh.antislip) {
            demand = std::clamp(demand, -grip, grip);
            veh.slipping = false;
        }
        if (std::abs(demand) > grip * (1.0 + 1e-9)) veh.slipping = true;
        else if (std::abs(demand) < kSlideShare * grip || demand == 0.0) veh.slipping = false;
        veh.tractiveForce = veh.slipping ? std::copysign(kSlideShare * grip, demand) : demand;
        const double grade = -d.mass * kGravity * t.y; // t is a unit vector: t.y = sin(slope)

        const double drag = 0.5 * kAirDensity * d.dragArea * veh.v * veh.v * (i == lead ? 1.0 : kTrailingDragShare);
        const double rolling = d.rollingResistance * d.mass * 1e-3;
        const double curve = curveResistance(curveRadius(track, veh.pos), d.gauge) * 1e-3 * d.mass * kGravity;

        ChainBody& b = scratch.bodies[i];
        b.mass = d.mass;
        b.v = veh.v;
        b.force = veh.tractiveForce + grade;
        // Wheel lock: a brake stronger than the rail's grip slides the wheels while moving.
        const double brakeDemand = veh.brake * d.maxBrakeForce * veh.brakeScale + veh.handbrake * d.handBrakeForce;
        const double brakeGrip = mu * d.mass * kGravity;
        if (std::abs(veh.v) < kSkidSpeed || brakeDemand < kSlideShare * brakeGrip) veh.skidding = false;
        else if (brakeDemand > brakeGrip) veh.skidding = true;
        const double braking = veh.skidding ? kSlideShare * brakeGrip : brakeDemand;
        b.resist = braking + rolling + curve + drag;
    }

    solveChain(scratch.bodies, train.links, dt, scratch.solver);

    // Move along the track, leading vehicle first so it is the one that forces trailing points.
    scratch.moved.assign(n, 0.0);
    bool stopped = false;
    double stopMove = 0.0;
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t i = trainSpeed >= 0.0 ? k : n - 1 - k;
        TrainVehicle& veh = train.vehicles[i];
        veh.v = stopped ? 0.0 : scratch.bodies[i].v;
        veh.previous = veh.pos;
        // Behind a vehicle stopped by the end of the track the rest only closes up as far as it moved.
        double ds = stopped ? stopMove : veh.v * dt;
        // The end vehicles stop with their ends (not their centres) at the end of the track.
        bool endReached = false;
        if ((i == 0 || i == n - 1) && ds != 0.0) {
            const double reach = std::copysign(veh.def.length * 0.5, ds);
            const rail::AdvanceResult probe = track.advance(veh.pos, reach + ds);
            if (probe.blocked) {
                ds -= probe.unused;
                if (ds * reach < 0.0) ds = 0.0;
                endReached = true;
            }
        }
        scratch.crossings.clear();
        const rail::AdvanceResult r = track.advance(veh.pos, ds, &scratch.crossings);
        for (const rail::NodeCrossing& c : scratch.crossings) {
            if (track.isRunThrough(c.from)) {
                const rail::TrackNode& node = track.node(c.node);
                track.setSwitch(c.node, node.ends[1] == c.from ? rail::SwitchState::Straight
                                                               : rail::SwitchState::Diverging);
                if (events) events->runThrough.push_back(c.node);
            }
        }
        veh.pos = r.position;
        veh.lastMove = ds - r.unused;
        scratch.moved[i] = veh.lastMove;
        if (r.blocked || endReached) {
            veh.v = 0.0;
            train.blocked = true;
            if (!stopped) {
                stopped = true;
                stopMove = veh.lastMove;
            }
        }
    }
    if (stopped) {
        for (TrainVehicle& veh : train.vehicles) veh.v = 0.0;
    }
    for (std::size_t j = 0; j + 1 < n; ++j) {
        train.links[j].gap += scratch.moved[j] - scratch.moved[j + 1];
    }
}

bool trainOccupies(const Train& train, const rail::TrackNetwork& track, rail::NodeId node, double clearance) {
    for (const TrainVehicle& veh : train.vehicles) {
        const double reach = veh.def.length * 0.5 + clearance;
        for (const i8 dir : {i8{1}, i8{-1}}) {
            rail::TrackPosition p = veh.pos;
            p.direction = static_cast<i8>(p.direction * dir);
            double remaining = reach;
            while (remaining > 0.0) {
                const auto ahead = track.nodeAhead(p, remaining, false);
                if (!ahead) break;
                if (ahead->node == node) return true;
                const double step = ahead->distance + 1e-3;
                const auto r = track.advance(p, step);
                if (r.blocked) break;
                p = r.position;
                remaining -= step;
            }
        }
    }
    return false;
}

rail::TrackPosition interpolatedPosition(const rail::TrackNetwork& track, const TrainVehicle& v, double alpha) {
    if (v.previous.segment >= track.segments().size()) return v.pos;
    return track.advance(v.previous, v.lastMove * alpha).position;
}

std::vector<rail::TrackAnchor> anchorTrain(const Train& train, const rail::TrackNetwork& track) {
    std::vector<rail::TrackAnchor> anchors;
    anchors.reserve(train.vehicles.size());
    for (const TrainVehicle& v : train.vehicles) anchors.push_back(rail::makeAnchor(track, v.pos));
    return anchors;
}

void resolveTrain(Train& train, const rail::TrackNetwork& track, std::span<const rail::TrackAnchor> anchors) {
    const std::size_t n = train.vehicles.size();
    std::vector<std::optional<rail::TrackPosition>> found(n);
    std::size_t first = n;
    for (std::size_t i = 0; i < n && i < anchors.size(); ++i) {
        found[i] = rail::resolveAnchor(track, anchors[i]);
        if (found[i] && first == n) first = i;
    }
    if (first == n) {
        train.vehicles.clear();
        train.links.clear();
        return;
    }
    auto spacing = [&](std::size_t front) {
        return (train.vehicles[front].def.length + train.vehicles[front + 1].def.length) * 0.5 +
               std::max(train.links[front].gap, 0.0);
    };
    // Behind the first survivor: keep resolved positions, re-place lost ones from the neighbour.
    std::size_t keepEnd = n;
    for (std::size_t i = first + 1; i < n; ++i) {
        if (found[i]) continue;
        const auto r = track.advance(*found[i - 1], -spacing(i - 1));
        if (r.blocked) {
            keepEnd = i;
            break;
        }
        found[i] = r.position;
    }
    // Ahead of it.
    std::size_t keepBegin = first;
    for (std::size_t i = first; i-- > 0;) {
        const auto r = track.advance(*found[i + 1], spacing(i));
        if (r.blocked) break;
        if (!found[i]) found[i] = r.position;
        keepBegin = i;
    }
    for (std::size_t i = keepBegin; i < keepEnd; ++i) {
        TrainVehicle& v = train.vehicles[i];
        v.pos = *found[i];
        v.previous = v.pos;
        v.lastMove = 0.0;
    }
    train.vehicles.erase(train.vehicles.begin() + static_cast<std::ptrdiff_t>(keepEnd), train.vehicles.end());
    train.vehicles.erase(train.vehicles.begin(), train.vehicles.begin() + static_cast<std::ptrdiff_t>(keepBegin));
    const std::size_t linkEnd = keepEnd > 0 ? keepEnd - 1 : 0;
    train.links.erase(train.links.begin() + static_cast<std::ptrdiff_t>(std::min(linkEnd, train.links.size())),
                      train.links.end());
    train.links.erase(train.links.begin(),
                      train.links.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(keepBegin, train.links.size())));
}

} // namespace te::dyn
