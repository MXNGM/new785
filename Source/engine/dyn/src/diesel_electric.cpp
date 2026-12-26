#include "te/dyn/diesel_electric.hpp"

#include <algorithm>
#include <cmath>

namespace te::dyn {
namespace {

constexpr double kSlowStep = 0.1;          // thermal part runs at 10 Hz
constexpr double kOilGrace = 6.0;          // after firing the engine pump builds the pressure up [s]
constexpr double kPressureTau = 1.5;       // pump pressure response [s]
constexpr double kStarterDrain = 0.001;    // battery share per second while cranking
constexpr double kBaseDrain = 0.00002;     // lights, relays
constexpr double kPumpDrain = 0.00005;
constexpr double kChargeRate = 0.0005;     // generator charging a running loco's battery

double approach(double v, double target, double tau, double dt) {
    return v + (target - v) * (1.0 - std::exp(-dt / tau));
}

void shutDown(DieselState& s, DieselStop why) {
    s.running = false;
    s.cranking = false;
    s.crankTime = 0.0;
    s.runTime = 0.0;
    s.lastStop = why;
}

void stepThermal(const DieselDef& d, DieselState& s, double speed, double forceShare, double powerShare,
                 double h, double ambient) {
    const double rpmFrac = dieselRpmFraction(d, s);
    const double heat = s.running ? d.idleHeat + d.rpmHeat * rpmFrac + d.loadHeat * powerShare : 0.0;
    if (s.coolant >= d.fanOnAt) s.fan = s.running;
    if (s.coolant <= d.fanOffAt || !s.running) s.fan = false;
    if (s.coolant >= d.shuttersOpenAt) s.shutters = true;
    if (s.coolant <= d.shuttersCloseAt) s.shutters = false;
    const double cooling = d.radiator * (s.shutters ? 1.0 : 0.2) * (1.0 + (s.fan ? d.fanGain : 0.0)) *
                           (s.coolant - ambient);
    s.coolant += (heat - cooling) / d.coolantCapacity * h;
    s.oil = approach(s.oil, s.coolant + (s.running ? 6.0 : 0.0), 120.0, h);

    // Traction motors: heating with the square of the current, cooling by the blower and the speed.
    const double current = d.continuousCurrent > 0.0 ? forceShare / d.continuousCurrent : 0.0;
    const double cool = (1.6 - 0.6 * std::clamp(std::abs(speed) / 6.0, 0.0, 1.0)) * (s.motorBlowers ? 1.0 : 1.5); // ASSUMPTION: 1.5 without blowers
    s.motorTemp = approach(s.motorTemp, ambient + d.motorRise * current * current * cool, d.motorTau, h);
    if (s.motorTemp >= d.motorTrip) s.motorTripped = true;
    if (s.motorTemp <= d.motorReset) s.motorTripped = false;

    if (s.running && s.coolant >= d.coolantTrip) shutDown(s, DieselStop::Overheat);
}

} // namespace

void pressVigilance(DieselState& s, double speed) noexcept {
    s.vigilanceTimer = 0.0;
    s.vigilanceWarn = false;
    if (std::abs(speed) < 0.3) s.vigilanceTripped = false;
}

DieselState initialDieselState(const DieselDef& def, double ambient) noexcept {
    DieselState s;
    s.coolant = s.oil = s.motorTemp = ambient;
    s.fuel = def.fuelTank;
    return s;
}

void startDieselInstantly(const DieselDef& def, DieselState& s) noexcept {
    s.batteryOn = s.fuelPumpOn = s.oilPumpOn = true;
    s.starterHeld = s.stopHeld = false;
    s.running = true;
    s.cranking = false;
    s.rpm = def.idleRpm;
    s.fuelPressure = 3.0;
    s.oilPressure = def.oilPressureIdle;
    s.coolant = s.oil = 60.0;
    s.shutters = false;
    s.lastStop = DieselStop::None;
    s.output = 0.0;
    s.excitation = 0.0;
}

double stepDiesel(const DieselDef& d, DieselState& s, double notchFrac, double speed, double forceShare,
                  double powerShare, double dt, double ambient) noexcept {
    const bool battery = s.batteryOn && s.charge > 0.02;
    const double rpmFrac = dieselRpmFraction(d, s);

    // Pressures. A running engine drives its own pumps.
    const double fuelTarget = (s.running || (battery && s.fuelPumpOn)) && s.fuel > 0.0 ? 3.0 : 0.0;
    const double oilTarget = s.running ? d.oilPressureIdle + (d.oilPressureRated - d.oilPressureIdle) * rpmFrac : (battery && s.oilPumpOn ? 1.3 : 0.0);
    s.fuelPressure = approach(s.fuelPressure, fuelTarget, kPressureTau, dt);
    s.oilPressure = approach(s.oilPressure, oilTarget, kPressureTau, dt);

    double drain = s.batteryOn ? kBaseDrain : 0.0;
    if (battery && s.fuelPumpOn) drain += kPumpDrain;
    if (battery && s.oilPumpOn) drain += kPumpDrain;

    if (!s.running) {
        const bool canCrank = battery && s.starterHeld && s.oilPressure >= d.minOilStart &&
                              s.fuelPressure >= d.minFuelStart && s.charge >= d.minStartCharge;
        if (canCrank) {
            s.cranking = true;
            s.crankTime += dt;
            s.rpm = std::min(d.crankRpm, s.rpm + d.crankRpm * dt / 0.6);
            drain += kStarterDrain;
            if (s.crankTime >= d.crankSeconds) {
                s.running = true;
                s.cranking = false;
                s.crankTime = 0.0;
                s.lastStop = DieselStop::None;
                s.rpm = std::max(s.rpm, d.crankRpm);
            }
        } else {
            s.cranking = false;
            s.crankTime = 0.0;
            s.rpm = std::max(0.0, s.rpm - 200.0 * dt);
        }
    } else {
        const double n = std::clamp(notchFrac, 0.0, 1.0);
        const double span = 1.0 - d.idleNotchShare;
        const double travel = n <= d.idleNotchShare || span <= 0.0 ? (span <= 0.0 ? n : 0.0) : (n - d.idleNotchShare) / span;
        const double target = d.idleRpm + (d.maxRpm - d.idleRpm) * travel;
        s.rpm = target > s.rpm ? std::min(target, s.rpm + d.rpmUpRate * dt) : std::max(target, s.rpm - d.rpmDownRate * dt);
        s.charge = std::min(1.0, s.charge + kChargeRate * dt);
        s.runTime += dt;

        const double load = std::clamp(powerShare, 0.0, 1.0);
        s.fuelRate = d.idleFuelRate + (d.fullFuelRate - d.idleFuelRate) * std::max(load, 0.6 * rpmFrac);
        s.fuel = std::max(0.0, s.fuel - s.fuelRate / 3600.0 * dt);

        if (s.stopHeld) shutDown(s, DieselStop::Commanded);
        else if (s.fuel <= 0.0) shutDown(s, DieselStop::NoFuel);
        else if (s.runTime > kOilGrace && s.oilPressure < d.minOilRun) shutDown(s, DieselStop::LowOil);
        if (!s.running) s.fuelRate = 0.0;
    }
    s.charge = std::max(0.0, s.charge - drain * dt);

    s.slowAccum += dt;
    while (s.slowAccum >= kSlowStep) {
        s.slowAccum -= kSlowStep;
        stepThermal(d, s, speed, forceShare, powerShare, kSlowStep, ambient);
    }

    if (s.vigilanceOn && std::abs(speed) > d.vigilanceSpeed) {
        s.vigilanceTimer += dt;
        s.vigilanceWarn = s.vigilanceTimer > d.vigilanceInterval - d.vigilanceWarning;
        if (s.vigilanceTimer > d.vigilanceInterval) s.vigilanceTripped = true;
    } else if (!s.vigilanceOn) {
        s.vigilanceTimer = 0.0;
        s.vigilanceWarn = false;
        s.vigilanceTripped = false;
    }
    const bool traction = s.running && !s.motorTripped && !s.vigilanceTripped;
    const double want = traction ? std::clamp(notchFrac, 0.0, 1.0) : 0.0;
    const double tau = want > s.excitation ? d.excitationUpS : d.excitationDownS;
    s.excitation = tau > 0.0 ? s.excitation + (want - s.excitation) * std::min(1.0, dt / tau) : want;
    if (!traction) s.excitation = 0.0;
    s.powerCap = d.powerExponent > 0.0 ? std::pow(std::clamp(s.rpm / d.maxRpm, 0.0, 1.0), d.powerExponent) : 1.0;
    s.output = d.powerExponent > 0.0 ? s.excitation : std::min(s.excitation, s.rpm / d.maxRpm);
    return s.output;
}

} // namespace te::dyn
