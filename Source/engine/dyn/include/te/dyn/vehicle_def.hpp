#pragma once

// Rolling stock parameters (later loaded from data files). SI units: kg, m, N, W, m/s.

#include "te/dyn/air_brake.hpp"
#include "te/dyn/diesel_electric.hpp"

#include <string>
#include <vector>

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

// A cab device wired in the vehicle data: type (blower, heating, ...), the cab control that switches it and its lamp
// (names of Model785::cabControls). controlIndex / lampIndex are bound when the cab model is loaded (-1 = none).
struct DeviceDef {
    std::string type;
    std::string control;
    std::string lamp;
    bool needsBattery = true;
    bool needsRunning = false;
    double minRpm = 0.0; // engine speed needed [rpm], 0 = none
    double scale = 1.0;  // maxcurrent: share of the tractive force allowed; brakeprofile: share of the brake force
    double powerKw = 0.0; // heating: power taken from the engine [kW]
    int controlIndex = -1;
    int lampIndex = -1;
};

struct VehicleDef {
    std::string name;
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
    std::vector<DeviceDef> devices; // cab devices of this vehicle (.veh "device = ...")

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
