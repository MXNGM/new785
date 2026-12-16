#include "te/dyn/vehicle_def.hpp"

namespace te::dyn {
namespace {
constexpr double kG = 9.81;

// ASSUMPTIONS to be confirmed against real documentation:
// - 785 mm test stock: Westinghouse W driver's valve and triple valves (older narrow-gauge practice),
//   small reservoirs, passenger-like timing of the triple valve;
// - 1435 mm test stock: Oerlikon FV4a + ESt3 distributors, G (goods) timing.
AirBrakeDef wagonAir785() {
    AirBrakeDef a;
    a.distributor = Distributor::WestinghouseTriple;
    a.pipePerMeter = 0.8;
    a.auxVolume = 40.0;
    a.cylinderVolume = 12.6; // ZP/CH ratio gives ~3.8 bar at full equalization
    a.applyTime = 6.0;
    a.releaseTime = 15.0;
    return a;
}
AirBrakeDef wagonAir1435() {
    AirBrakeDef a;
    a.distributor = Distributor::OerlikonESt;
    a.auxVolume = 100.0;
    a.cylinderVolume = 15.0;
    a.applyTime = 25.0; // G
    a.releaseTime = 50.0;
    return a;
}
} // namespace

VehicleDef lxd2() {
    VehicleDef d;
    d.name = "Lxd2 (L45H)";
    d.label = "Lxd2";
    d.gauge = 0.785;           // built for 750 mm; used here on 785 mm
    d.mass = 32000.0;          // service mass 32 t (+6 %)
    d.length = 10.62;          // overall length
    d.width = 2.3;
    d.height = 2.6;            // 3.1 m above rail minus ~0.5 m floor
    d.axleBase = 5.5;          // bogie pivots 5500 mm (bogie wheelbase 1700 mm)
    d.dragArea = 5.0;
    d.maxBrakeForce = 0.11 * d.mass * kG; // 4 x 8" cylinders, one block per wheel (rigging ratio assumed)
    d.handBrakeForce = 0.08 * d.mass * kG; // ASSUMPTION: screw hand brake on one bogie
    d.air = wagonAir785();
    d.air.auxVolume = 50.0;
    d.air.cylinderVolume = 16.0; // 4 x 8" cylinders + piping
    d.air.driverValve = DriverValve::WestinghouseW; // ASSUMPTION: valve type not in the DSU
    d.air.mainVolume = 2 * 150.0;  // two main reservoirs (volume assumed)
    d.air.compressorRate = 25.0;   // 90 m^3/h, three-cylinder two-stage
    d.air.governorOn = 6.5;        // ASSUMPTION
    d.air.governorOff = 8.0;
    d.air.independentBrake = true;
    // Traction: MB 836 Bb 450 KM (330.8 kW) at 1450 rpm, TH1 hydraulic transmission.
    d.notches = 8;                 // ASSUMPTION: engine speed positions not in the DSU
    d.maxTractiveForce = 102900.0; // starting effort at 32 t, mu = 0.33
    d.maxPower = 270500.0;         // power at the wheel rims
    d.maxSpeed = 30.0 / 3.6;
    d.adhesionMass = d.mass;
    d.adhesion = 0.33;
    d.sander = true; // ASSUMPTION
    return d;
}

VehicleDef wls150() {
    VehicleDef d;
    d.name = "WLs150 (Lyd2)";
    d.label = "Lyd2";
    d.gauge = 0.785;
    d.mass = 18000.0;          // service mass 18 t
    d.length = 5.72;
    d.width = 2.055;
    d.height = 2.55;           // 3.05 m above rail minus ~0.5 m floor
    d.axleBase = 2.0;          // outer axles of the rigid frame
    d.axles = 3;
    d.rigidFrame = true;
    d.dragArea = 4.0;
    d.maxBrakeForce = 0.12 * d.mass * kG;  // ASSUMPTION: cylinders and rigging not known
    d.handBrakeForce = 0.08 * d.mass * kG; // ASSUMPTION: screw hand brake
    // Independent (direct) Westinghouse brake on the loco only: no brake pipe valve, no distributor.
    d.air.distributor = Distributor::None;
    d.air.driverValve = DriverValve::None;
    d.air.independentBrake = true;
    d.air.maxCylinder = 3.5;       // ASSUMPTION
    d.air.cylinderVolume = 8.0;    // ASSUMPTION
    d.air.mainVolume = 100.0;      // ASSUMPTION
    d.air.compressorRate = 6.0;    // ASSUMPTION: engine-driven compressor
    d.air.governorOn = 6.5;        // ASSUMPTION
    d.air.governorOff = 8.0;
    // 150 KM (110 kW); ~15 % gearbox losses ASSUMED. 40.7 kN starting effort (mu 0.23 at 18 t).
    d.notches = 5;                 // ASSUMPTION: stands in for gear + throttle until M6
    d.maxTractiveForce = 40700.0;
    d.maxPower = 93500.0;
    d.maxSpeed = 30.0 / 3.6;
    d.adhesionMass = d.mass;
    d.adhesion = 0.25;
    d.sander = false;              // unknown (docs/vehicles/wls150.md)
    return d;
}

VehicleDef testWagon785(bool loaded) {
    VehicleDef d;
    d.name = loaded ? "test wagon 785 (loaded)" : "test wagon 785 (empty)";
    d.mass = loaded ? 22000.0 : 6500.0;
    d.length = 9.0;
    d.axleBase = 5.0;
    d.width = 2.05;
    d.dragArea = 3.0;
    // Empty/loaded changeover: roughly the same deceleration either way.
    d.maxBrakeForce = 0.12 * d.mass * kG;
    d.handBrakeForce = 0.1 * 6500.0 * kG; // ASSUMPTION: one bogie, sized for the tare
    d.air = wagonAir785();
    return d;
}

VehicleDef sm42() {
    VehicleDef d;
    d.name = "SM42 (Fablok 6D)";
    d.label = "SM42";
    d.gauge = 1.435;
    // Data: DSU SM42 (JSW Logistics 2019) via docs/vehicles/sm42.md.
    d.mass = 74000.0;     // service mass with full supplies and 2 people (70 t dry)
    d.length = 14.24;
    d.width = 3.17;
    d.height = 3.3;       // 4.285 m above rail minus ~1.0 m floor
    d.axleBase = 7.5;     // bogie pivots 7500 mm (bogie wheelbase 2600 mm)
    d.dragArea = 8.0;
    d.maxBrakeForce = 0.13 * d.mass * kG;
    d.handBrakeForce = 0.08 * d.mass * kG; // ASSUMPTION: hand brake in each cab, one bogie
    d.air = wagonAir1435();
    d.air.applyTime = 4.0; // loco brake in P
    d.air.releaseTime = 17.0;
    d.air.driverValve = DriverValve::OerlikonFV4a; // Oerlikon brake (sources); FV4a assumed
    d.air.mainVolume = 800.0;      // main reservoir 800 l
    d.air.compressorRate = 3400.0 / 60.0; // 3400 l/min at rated engine speed
    d.air.governorOn = 7.0;        // compressor idles at 0.8 MPa, restarts at 0.7 MPa
    d.air.governorOff = 8.0;
    d.air.independentBrake = true;
    // Traction: a8C22 588 kW at 1000 rpm, generator LSPa-740, 4 x LSa-430 (173 kW continuous).
    d.notches = 11;                // controller 0..11 (DSU table 2)
    d.maxTractiveForce = 245000.0; // starting effort (DSU; Wikipedia: 228 kN)
    d.motors = 4;
    d.maxPower = 588000.0 * 0.80;  // diesel power x generator 0.92 x motors 0.90 x gear, less auxiliaries
    d.maxSpeed = 90.0 / 3.6;
    d.adhesionMass = d.mass;
    d.adhesion = 0.34;             // ASSUMPTION
    d.sander = true;
    DieselDef& e = d.diesel;
    e.present = true;
    e.idleRpm = 496.0;             // DSU
    e.maxRpm = 1000.0;
    e.crankRpm = 127.0;            // steady cranking speed (DSU)
    e.minOilStart = 0.7;           // 0.07 MPa (DSU)
    e.minOilRun = 2.0;             // ASSUMPTION: trip well below the 0.27-0.30 MPa idle minimum
    e.oilPressureIdle = 3.0;       // 0.27-0.30 MPa at idle
    e.oilPressureRated = 5.0;      // 0.5 MPa at rated power
    e.idleNotchShare = 4.0 / 11.0; // positions 1-4 all run at the idle speed (DSU)
    e.fuelTank = 2840.0;
    e.fullFuelRate = 155.0;        // 224 g/kWh at 588 kW
    e.idleFuelRate = 25.0;         // ASSUMPTION
    e.coolantCapacity = 5.5e6;     // ~900 kg water plus the engine block
    e.radiator = 4660.0;           // sized for ~80 C at full load, 15 C ambient (outlet norm 80 C)
    e.continuousCurrent = 272.5 / 556.0; // continuous / short-circuit current of the motors (DSU)
    d.coupler.slack = 0.03;
    d.coupler.tensionStiffness = 1.0e7;
    d.coupler.bufferStiffness = 4.0e6;
    d.coupler.bufferStroke = 0.105;
    d.coupler.solidStiffness = 1.0e8;
    d.coupler.damping = 3.0e5;
    return d;
}

VehicleDef testWagon1435(bool loaded) {
    VehicleDef d = testWagon785(loaded);
    d.name = loaded ? "Eaos 430Wa (loaded)" : "Eaos 430Wa (empty)";
    d.gauge = 1.435;
    d.mass = loaded ? 79700.0 : 21200.0; // tare 21.2 t, payload 58.5 t (docs/vehicles/eaos.md)
    d.length = 14.04;
    d.width = 3.04;
    d.height = 3.29;
    d.axleBase = 9.0;
    d.dragArea = 6.0;
    d.maxBrakeForce = 0.12 * d.mass * kG;
    d.handBrakeForce = 0.1 * 21200.0 * kG; // ASSUMPTION: one bogie, sized for the tare
    d.air = wagonAir1435();
    d.coupler = sm42().coupler;
    return d;
}

} // namespace te::dyn
