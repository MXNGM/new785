#pragma once

// Diesel-electric powertrain of one locomotive: battery, fuel and oil pumps, starter, engine
// speed governor, cooling, traction-motor heating, fuel. Plain data stepped at a fixed rate; the
// slow thermal part runs at a divided rate. All numbers are in SI units except where noted.
// Only the driven loco's notch reaches it; its output scales the tractive effort.

namespace te::dyn {

struct DieselDef {
    bool present = false; // false = legacy loco: traction is available at once
    double idleRpm = 400.0;
    double maxRpm = 1000.0;
    double crankRpm = 130.0;
    double crankSeconds = 2.5;      // cranking before the engine fires
    double rpmUpRate = 180.0;       // [rpm/s]
    double rpmDownRate = 300.0;
    double minOilStart = 0.8;       // oil pressure needed to crank [bar]
    double minFuelStart = 1.0;      // fuel pressure needed to crank [bar]
    double minOilRun = 0.8;         // engine trips below this once running [bar]
    double oilPressureIdle = 1.5;   // oil pressure at idle [bar]
    double oilPressureRated = 4.5;  // at maximum speed
    double idleNotchShare = 0.0;    // lowest share of the controller travel that runs above idle speed
    double minStartCharge = 0.15;   // battery state of charge needed to crank
    double fuelTank = 2840.0;       // [l]
    double idleFuelRate = 12.0;     // [l/h]
    double fullFuelRate = 150.0;    // [l/h]
    double idleHeat = 45000.0;      // heat to the coolant [W]
    double rpmHeat = 100000.0;      // extra at full rpm, unloaded [W]
    double loadHeat = 340000.0;     // extra at full load [W]
    double coolantCapacity = 3.5e6; // [J/K]
    double radiator = 3690.0;       // [W/K] with open shutters, fan off
    double fanGain = 0.6;           // fan adds this fraction
    double shuttersOpenAt = 75.0;   // [C]
    double shuttersCloseAt = 70.0;
    double fanOnAt = 82.0;
    double fanOffAt = 78.0;
    double coolantWarn = 92.0;
    double coolantTrip = 98.0;      // engine shuts down
    double continuousCurrent = 0.55; // continuous traction current as a share of the starting one
    double motorRise = 110.0;       // motor temperature rise at the continuous current [K]
    double motorTau = 600.0;        // motor thermal time constant [s]
    double motorTrip = 160.0;       // traction cut out [C]
    double motorReset = 130.0;
    double vigilanceInterval = 60.0; // ASSUMPTION: the driver must press the vigilance button this often [s]
    double vigilanceWarning = 6.0;   // warning before the emergency brake [s]
    double vigilanceSpeed = 1.0;     // active above this speed [m/s]
    // Generator: excitation follows the controller with these time constants (0 = at once); the power the
    // engine gives is maxPower * (rpm / maxRpm)^powerExponent (0 = follows the controller only); below
    // hyperbolaSpeed the force is capped by the current, not the power (0 = 0.1 m/s).
    double excitationUpS = 0.0;
    double excitationDownS = 0.0;
    double powerExponent = 0.0;
    double hyperbolaSpeed = 0.0;
};

enum class DieselStop : unsigned char { None, Commanded, NoFuel, LowOil, Overheat, Stalled };

struct DieselState {
    // Switches (set by commands).
    bool batteryOn = false;
    bool fuelPumpOn = false;
    bool oilPumpOn = false;
    bool starterHeld = false;
    bool stopHeld = false;
    bool vigilanceOn = false;  // czuwak switched on (off by default, a real one cannot be)
    bool vigilanceWarn = false;
    bool vigilanceTripped = false;
    double vigilanceTimer = 0.0;

    bool running = false;
    bool cranking = false;
    bool fan = false;
    bool shutters = false;
    bool motorTripped = false;
    bool motorBlowers = true;  // traction motor blowers run (set by the vehicle devices; true without a blower device)
    DieselStop lastStop = DieselStop::None;

    double rpm = 0.0;
    double crankTime = 0.0;
    double runTime = 0.0;      // seconds since the engine fired (oil pressure grace)
    double fuelPressure = 0.0; // [bar]
    double oilPressure = 0.0;  // [bar]
    double charge = 0.9;       // battery 0..1
    double coolant = 15.0;     // [C]
    double oil = 15.0;
    double motorTemp = 15.0;
    double fuel = 0.0;         // [l]
    double fuelRate = 0.0;     // [l/h] (telemetry)
    double slowAccum = 0.0;
    double output = 0.0;       // 0..1 share of the notch the traction chain may use now
    double excitation = 0.0;   // generator excitation 0..1 (lags the controller)
    double powerCap = 1.0;     // share of maxPower the engine gives at its speed now
};

// Driver presses the vigilance button: restarts the timer; clears a trip once standing.
void pressVigilance(DieselState& s, double speed) noexcept;

[[nodiscard]] DieselState initialDieselState(const DieselDef& def, double ambient = 15.0) noexcept;
// Engine at idle, warm, all switches on (for tests and the autostart command).
void startDieselInstantly(const DieselDef& def, DieselState& s) noexcept;

// One fixed tick. notchFrac = requested notch / notches (0 for a loco nobody drives), speed in m/s,
// force = tractive force of the last tick [N] relative to maxForce. Returns the usable share
// (also stored in s.output).
double stepDiesel(const DieselDef& def, DieselState& s, double notchFrac, double speed, double forceShare,
                  double powerShare, double dt, double ambient = 15.0) noexcept;

// 0 at idle, 1 at maximum speed.
[[nodiscard]] inline double dieselRpmFraction(const DieselDef& def, const DieselState& s) noexcept {
    const double f = (s.rpm - def.idleRpm) / (def.maxRpm - def.idleRpm);
    return f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f);
}

} // namespace te::dyn
