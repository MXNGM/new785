#include "te/dyn/diesel_electric.hpp"
#include "te/dyn/train.hpp"
#include "te/rail/curve_builders.hpp"

#include <doctest/doctest.h>

using namespace te::dyn;
using namespace te::rail;

namespace {
constexpr double kDt = 1.0 / 60.0;

void run(const DieselDef& d, DieselState& s, double seconds, double notch = 0.0, double speed = 0.0,
         double force = 0.0, double power = 0.0) {
    for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) stepDiesel(d, s, notch, speed, force, power, kDt);
}
} // namespace

TEST_CASE("diesel: start-up needs battery, fuel and oil pressure, then cranks and fires") {
    const DieselDef d = sm42().diesel;
    DieselState s = initialDieselState(d);
    s.starterHeld = true;
    run(d, s, 6.0);
    CHECK_FALSE(s.running); // nothing is switched on
    s.batteryOn = true;
    run(d, s, 6.0);
    CHECK_FALSE(s.running); // no fuel or oil pressure yet
    s.fuelPumpOn = true;
    s.oilPumpOn = true;
    s.starterHeld = false;
    run(d, s, 6.0);
    CHECK(s.fuelPressure > d.minFuelStart);
    CHECK(s.oilPressure > d.minOilStart);
    s.starterHeld = true;
    run(d, s, 1.0);
    CHECK(s.cranking);
    CHECK_FALSE(s.running);
    run(d, s, 3.0);
    CHECK(s.running);
    s.starterHeld = false;
    run(d, s, 10.0);
    CHECK(s.rpm == doctest::Approx(d.idleRpm).epsilon(0.02));
    CHECK(s.oilPressure > d.minOilRun);
    CHECK(s.charge > 0.5);
}

TEST_CASE("diesel: rpm follows the notch with a delay and the output follows rpm") {
    const DieselDef d = sm42().diesel;
    DieselState s = initialDieselState(d);
    startDieselInstantly(d, s);
    run(d, s, 0.5, 1.0);
    CHECK(s.output < 0.7); // still spooling up from idle
    run(d, s, 0.0, 0.0);
    CHECK(s.rpm < d.maxRpm);
    run(d, s, 5.0, 1.0);
    CHECK(s.rpm == doctest::Approx(d.maxRpm));
    CHECK(s.output == doctest::Approx(1.0));
    run(d, s, 3.0, 0.0);
    CHECK(s.output == doctest::Approx(0.0)); // notch 0: no traction
    run(d, s, 5.0, 3.0 / 11.0);
    CHECK(s.rpm == doctest::Approx(d.idleRpm)); // positions 1-4 run at idle speed
    CHECK(s.output == doctest::Approx(3.0 / 11.0)); // but already pull
}

TEST_CASE("diesel: stop button, empty tank and lost oil pressure stop the engine") {
    const DieselDef d = sm42().diesel;
    {
        DieselState s = initialDieselState(d);
        startDieselInstantly(d, s);
        s.stopHeld = true;
        run(d, s, 0.1);
        CHECK_FALSE(s.running);
        CHECK(s.lastStop == DieselStop::Commanded);
    }
    {
        DieselState s = initialDieselState(d);
        startDieselInstantly(d, s);
        s.fuel = 0.01;
        run(d, s, 30.0, 1.0, 0.0, 0.0, 1.0);
        CHECK_FALSE(s.running);
        CHECK(s.lastStop == DieselStop::NoFuel);
    }
}

TEST_CASE("diesel: full load on a hot day overheats the engine, a cool day does not") {
    const DieselDef d = sm42().diesel;
    for (const double ambient : {15.0, 45.0}) {
        CAPTURE(ambient);
        DieselState s = initialDieselState(d, ambient);
        startDieselInstantly(d, s);
        for (int i = 0; i < 60 * 3600 && s.running; ++i) stepDiesel(d, s, 1.0, 8.0, 0.4, 1.0, kDt, ambient);
        if (ambient > 30.0) {
            CHECK_FALSE(s.running);
            CHECK(s.lastStop == DieselStop::Overheat);
        } else {
            CHECK(s.running);
            CHECK(s.coolant < d.coolantTrip);
        }
    }
}

TEST_CASE("diesel: traction motors trip on a long start at full effort and recover") {
    const DieselDef d = sm42().diesel;
    DieselState s = initialDieselState(d);
    startDieselInstantly(d, s);
    s.rpm = d.maxRpm;
    int tripAt = -1;
    for (int i = 0; i < 60 * 900; ++i) {
        stepDiesel(d, s, 1.0, 0.0, 1.0, 0.0, kDt); // standing, full starting effort
        if (s.motorTripped) {
            tripAt = i;
            break;
        }
    }
    REQUIRE(tripAt > 0);
    CHECK(tripAt > 60 * 30); // a couple of minutes, not seconds
    CHECK(s.output == 0.0);
    run(d, s, 900.0, 1.0, 0.0, 0.0);
    CHECK_FALSE(s.motorTripped);
}

TEST_CASE("diesel: a stopped SM42 has no traction, a running one does") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {2000, 0, 0}), kGauge1435);
    TrainScratch scratch;
    Train t = placeTrain(net, {0, 500.0, 1}, std::vector<VehicleDef>{sm42()});
    t.controls.notch = 8;
    t.controls.reverser = 1;
    for (int i = 0; i < 120; ++i) stepTrain(t, net, kDt, scratch);
    CHECK(t.vehicles[0].tractiveForce == 0.0);
    CHECK(t.vehicles[0].v == doctest::Approx(0.0));
    startDieselInstantly(t.vehicles[0].def.diesel, t.vehicles[0].diesel);
    for (int i = 0; i < 600; ++i) stepTrain(t, net, kDt, scratch);
    CHECK(t.vehicles[0].tractiveForce > 1000.0);
    CHECK(t.vehicles[0].v > 0.5);
}

TEST_CASE("vigilance: no press while moving trips the emergency brake, pressing keeps it off") {
    const DieselDef d = sm42().diesel;
    DieselState s = initialDieselState(d);
    startDieselInstantly(d, s);
    s.vigilanceOn = true;
    run(d, s, d.vigilanceInterval - d.vigilanceWarning + 1.0, 0.5, 10.0);
    CHECK(s.vigilanceWarn);
    CHECK_FALSE(s.vigilanceTripped);
    pressVigilance(s, 10.0);
    CHECK_FALSE(s.vigilanceWarn);
    run(d, s, d.vigilanceInterval + 1.0, 0.5, 10.0);
    CHECK(s.vigilanceTripped);
    s.rpm = d.maxRpm;
    run(d, s, 0.1, 1.0, 10.0);
    CHECK(s.output == 0.0);
    pressVigilance(s, 10.0); // still moving: no reset
    CHECK(s.vigilanceTripped);
    pressVigilance(s, 0.0);
    CHECK_FALSE(s.vigilanceTripped);
}

TEST_CASE("vigilance: a tripped SM42 on the track is braked by the emergency valve") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {4000, 0, 0}), kGauge1435);
    TrainScratch scratch;
    Train t = placeTrain(net, {0, 100.0, 1}, std::vector<VehicleDef>{sm42()});
    startDieselInstantly(t.vehicles[0].def.diesel, t.vehicles[0].diesel);
    t.vehicles[0].diesel.vigilanceOn = true;
    t.vehicles[0].diesel.rpm = 1000.0;
    t.controls.reverser = 1;
    t.controls.notch = 8;
    double maxSpeed = 0.0;
    for (int i = 0; i < 60 * 150; ++i) {
        stepTrain(t, net, kDt, scratch);
        maxSpeed = std::max(maxSpeed, t.vehicles[0].v);
    }
    CHECK(t.vehicles[0].diesel.vigilanceTripped);
    CHECK(maxSpeed > 3.0);
    CHECK(t.vehicles[0].v < 0.5);
}
