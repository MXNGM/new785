#pragma once

// Rolling stock parameters (later loaded from data files). SI units: kg, m, N, W, m/s.

#include "te/dyn/air_brake.hpp"
#include "te/dyn/diesel_electric.hpp"

#include <string>

namespace te::dyn {

// Draw gear + buffers between two vehicles, as seen from one vehicle end. A coupler uses the
// softer (averaged) values of the two ends.
struct CouplerDef {
    double slack = 0.02;              // free play between buffers touching and the coupler pulling [m]
    double tensionStiffness = 4.0e6;  // draw gear [N/m]
    double bufferStiffness = 2.0e6;   // buffer springs [N/m]
    double bufferStroke = 0.07;       // after this compression the buffers go solid [m]
    double solidStiffness = 4.0e7;    // [N/m]
    double damping = 1.0e5;           // when engaged (tension or compression) [N s/m]
};

struct VehicleDef {
    std::string name;
    std::string generatorName; // chosen .785.gen, "" = the original generator
    std::string gearboxName;   // chosen .785.gbx, "" = the original gearbox
    double chosenEngineKw = 0.0;    // power of the chosen engine (info.power_kw from its design), 0 = original
    double chosenGeneratorKw = 0.0; // continuous power of the chosen generator, 0 = no limit
    double chosenMotorKw = 0.0;     // continuous power of one chosen traction motor, 0 = the original
    double originalMaxPower = -1.0; // maxPower of the .veh before any chosen component changed it
    std::string motorName;          // chosen .785.tm, "" = the original traction motors
    int motors = 0;                 // traction motors on the vehicle (0 = one per axle)
    std::string engineName; // chosen .785.eng, "" = the original engine of the .veh
    std::string label;         // painted on the sides (series, e.g. "Lxd2"); empty = none
    double mass = 10000.0;     // incl. load [kg]
    double length = 8.0;       // over buffers [m]
    double width = 2.1;        // body (visual) [m]
    double height = 1.8;       // body above the floor (visual) [m]
    double axleBase = 4.0;     // outer axles / bogie centres; the body follows this chord [m]
    double gauge = 0.785;

    // Resistance: rolling (per tonne), aerodynamic (lead vehicle full, trailing ones a fraction).
    double rollingResistance = 25.0; // [N/t]
    double dragArea = 3.2;           // Cd * frontal area [m^2]

    // Brake: friction force at maximum cylinder pressure (air.maxCylinder); pneumatics in `air`.
    double maxBrakeForce = 0.0; // [N]
    double handBrakeForce = 0.0; // hand (parking) brake fully wound [N]; 0 = none
    AirBrakeDef air;

    // Traction (all zero = unpowered).
    int notches = 0;
    int brakeNotches = 0;          // controller positions below 0 working the independent brake (SM42: H14E6 on its shaft)
    double maxTractiveForce = 0.0; // starting effort [N]
    double maxPower = 0.0;         // at the rail [W]
    double maxSpeed = 0.0;         // tractive effort fades to 0 at this speed [m/s]
    double adhesionMass = 0.0;     // mass on driven axles [kg]
    double adhesion = 0.25;        // usable adhesion coefficient on dry rail (starting effort limit)
    bool sander = false;           // sand boxes: more adhesion while sanding
    DieselDef diesel;              // diesel-electric powertrain (present = false: traction at once)

    // Running gear (drawn now; guided along the track later): bogies, or all axles in one rigid
    // frame (e.g. WLs150, "C"). axleBase = bogie pivots or outer axles.
    int axles = 4;
    bool rigidFrame = false;

    CouplerDef coupler;

    [[nodiscard]] bool powered() const noexcept { return notches > 0 && maxTractiveForce > 0.0; }
};

// Lxd2 (L45H, FAUR), narrow gauge, diesel-hydraulic Bo'Bo'. Data: DSU-L45H (Muzeum Kolejnictwa, 2011).
[[nodiscard]] VehicleDef lxd2();
// WLs150 (PKP Lyd2), narrow gauge, diesel-mechanical C, independent brake only. docs/vehicles/wls150.md.
// The mechanical gearbox comes in M6; here traction uses controller notches like the others.
[[nodiscard]] VehicleDef wls150();
// SM42 (Fablok 6D), standard gauge, diesel-electric Bo'Bo'. Data: pl.wikipedia, transportszynowy.pl.
[[nodiscard]] VehicleDef sm42();
// Four-axle freight test wagons (generic until real wagon data exists), empty or loaded.
[[nodiscard]] VehicleDef testWagon785(bool loaded);
[[nodiscard]] VehicleDef testWagon1435(bool loaded);

} // namespace te::dyn
