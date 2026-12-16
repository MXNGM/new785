#pragma once

// Automatic air brake, simulated as pressures (gauge, bar) in real volumes (litres):
//   ZG  main reservoir (loco, compressor)        PG  brake pipe (one cell per vehicle)
//   ZW  equalizing reservoir (driver's valve)    ZP  auxiliary reservoir
//   ZS  control reservoir (graduated-release distributors)
//   CH  brake cylinder (automatic) + independent (loco's direct brake)
// Different hardware is selected per vehicle: not every loco has an Oerlikon valve.
// Values follow UIC 540/541 (5.0 bar pipe, 3.8 bar max cylinder, 1.5 bar full service).

#include "te/core/types.hpp"

#include <span>
#include <vector>

namespace te::dyn {

enum class DriverValve : u8 {
    None,         // no driver's brake valve (wagon, or loco without automatic brake control)
    OerlikonFV4a, // relay valve with equalizing reservoir: graduated service positions, self-lapping
    WestinghouseW // older non-self-lapping valve: Service vents the pipe for as long as it is held
};
enum class Distributor : u8 {
    None,              // through pipe only (no brake on the vehicle)
    OerlikonESt,       // ESt3/ESt4: control reservoir, graduated application AND release, quick service
    WestinghouseTriple // triple valve: compares pipe with ZP, any pipe rise releases fully (exhaustible)
};
// Driver's brake valve handle (Polish names in comments).
enum class ValvePosition : u8 {
    Fill,      // napełnianie (main reservoir -> pipe; FV4a up to ~6 bar, then overcharge removed slowly)
    Running,   // jazda
    Lap,       // odcięcie (pipe isolated)
    Service,   // hamowanie (FV4a: depth 0..1 sets the reduction; W: vents while held)
    Emergency, // hamowanie nagłe
};

struct AirBrakeDef {
    Distributor distributor = Distributor::None;
    double pipePerMeter = 0.8;    // brake pipe volume [L/m] (1" pipe ~0.8)
    double auxVolume = 100.0;     // ZP [L]
    double cylinderVolume = 15.0; // CH incl. piping [L]
    double controlVolume = 9.0;   // ZS [L] (ESt)
    double maxCylinder = 3.8;     // ESt pressure limit; a triple valve ends where ZP and CH equalize
    double applyTime = 25.0;      // CH to 95 % [s] (UIC: G 18-30, P 3-5)
    double releaseTime = 50.0;    // CH down to 0.4 bar [s] (UIC: G 45-60, P 15-20)
    double leak = 0.002;          // pipe leakage [L/s per bar]

    // Loco equipment.
    DriverValve driverValve = DriverValve::None;
    double runningPressure = 5.0;
    double mainVolume = 0.0;     // ZG [L]
    double compressorRate = 0.0; // free air delivery [L/s]
    double governorOn = 8.0;     // compressor starts below [bar]
    double governorOff = 10.0;   // and stops above
    bool independentBrake = false; // direct brake valve acting on this vehicle's cylinders

    // Wear and leaks (set per vehicle in Nowa jazda). Tightness 1 = no leak; below, the share (1 - tightness)
    // of the pressure is lost every second (ASSUMPTION: range 0.9 .. 1).
    double padWear = 0.0;           // 0 = new blocks, 1 = worn out
    double cylinderTightness = 1.0; // brake cylinders
    double pipeTightness = 1.0;     // brake pipe (PG) of this vehicle
    double mainTightness = 1.0;     // ZG
    double auxTightness = 1.0;      // ZP
};

// Braking force share left by worn blocks (ASSUMPTION: fully worn blocks give half the force).
[[nodiscard]] inline double padFactor(double wear) noexcept { return 1.0 - 0.5 * (wear < 0.0 ? 0.0 : wear > 1.0 ? 1.0 : wear); }

struct AirState {
    double pipe = 0.0, aux = 0.0, control = 0.0, cylinder = 0.0, independent = 0.0, main = 0.0,
           equalizing = 0.0;
    bool compressorOn = false;
    double compressorFactor = 1.0; // 0..1 drive of the compressor (engine speed), set by the train
    bool applying = false; // distributor in application (for the quick-service one-shot)

    [[nodiscard]] double brakeCylinder() const noexcept { return cylinder > independent ? cylinder : independent; }
};

struct AirControls {
    ValvePosition valve = ValvePosition::Running;
    double service = 0.0;     // FV4a service depth 0 (first stage) .. 1 (full service)
    double independent = 0.0; // direct brake 0..1
    bool releaser = false;    // odluźniacz held: releases the automatic brake of the cab vehicle only
};

// Fully charged, brakes released (or empty if the vehicle has no source of air).
[[nodiscard]] AirState chargedAir(const AirBrakeDef& def, double runningPressure = 5.0);

// One vehicle of the brake system as seen by the solver.
struct AirVehicle {
    const AirBrakeDef* def = nullptr;
    AirState* state = nullptr;
    double length = 0.0; // brake pipe length [m]
    bool hoseToNext = true; // pipe connected to the next vehicle (couplings, cocks open)
    bool cab = false;       // its driver's valve / independent brake is the one being operated
    bool ventFront = false, ventRear = false; // open end cock with nothing joined: pipe to atmosphere
};

// Advances the whole train's brake system by dt (internally substepped). Only the vehicle marked
// `cab` operates its driver's valve and independent brake with `controls`.
void stepAirBrakes(std::span<AirVehicle> vehicles, const AirControls& controls, double dt,
                   std::vector<double>& scratch);

} // namespace te::dyn
