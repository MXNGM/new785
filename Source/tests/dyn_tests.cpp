#include "te/dyn/cab_keys.hpp"
#include "te/dyn/fiz_import.hpp"
#include "te/dyn/train.hpp"
#include "te/rail/curve_builders.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <vector>

using namespace te::dyn;
using namespace te::rail;

namespace {
constexpr double kDt = 1.0 / 60.0;

std::vector<VehicleDef> freightTrain(int wagons, bool loaded) {
    std::vector<VehicleDef> defs{lxd2()};
    for (int i = 0; i < wagons; ++i) defs.push_back(testWagon785(loaded));
    return defs;
}

bool sane(const Train& t) {
    for (const TrainVehicle& v : t.vehicles) {
        if (!std::isfinite(v.v) || std::abs(v.v) > 50.0) return false;
    }
    for (const ChainLink& l : t.links) {
        if (!std::isfinite(l.gap) || l.gap < -0.25 || l.gap > 0.3) return false;
    }
    return true;
}
} // namespace

TEST_CASE("chain: a pulled pair settles to a common speed with a stretched coupler") {
    std::vector<ChainBody> bodies(2);
    bodies[0].mass = 20000.0;
    bodies[1].mass = 10000.0;
    std::vector<ChainLink> links(1);
    links[0].def = combineCouplers(CouplerDef{}, CouplerDef{});
    std::vector<double> scratch;
    for (int i = 0; i < 600; ++i) {
        bodies[0].force = 30000.0;
        solveChain(bodies, links, kDt, scratch);
        links[0].gap += (bodies[0].v - bodies[1].v) * kDt;
    }
    CHECK(bodies[0].v == doctest::Approx(bodies[1].v).epsilon(1e-3));
    CHECK(bodies[1].v == doctest::Approx(30000.0 / 30000.0 * 10.0).epsilon(0.02)); // a = 1 m/s^2, 10 s
    // Steady state: the coupler carries the rear body's share, F * m1 / (m0 + m1) = 10 kN.
    CHECK(links[0].force == doctest::Approx(10000.0).epsilon(0.02));
    CHECK(links[0].gap > links[0].def.slack);
}

TEST_CASE("train: 30 loaded wagons start, run and brake without instability or rollback") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {6000, 0, 0}), kGauge785);
    Train train = placeTrain(net, {0, 400.0, 1}, freightTrain(30, true));
    REQUIRE(train.vehicles.size() == 31);
    REQUIRE(train.links.size() == 30);

    TrainScratch scratch;
    train.controls = {8, 1, {}};
    bool ok = true;
    for (int i = 0; i < 60 * 240 && ok; ++i) {
        stepTrain(train, net, kDt, scratch);
        ok = sane(train);
    }
    REQUIRE(ok);
    const double cruise = train.speed() * 3.6;
    CHECK(cruise > 12.0); // Lxd2 (270 kW at the rims) with 680 t
    CHECK(cruise < 30.5);

    train.controls.notch = 0;
    train.controls.air.valve = ValvePosition::Service; // W valve: vents the pipe while held
    const double x0 = net.worldPosition(train.vehicles[0].pos).x;
    double minV = 0.0;
    int ticks = 0;
    for (; ticks < 60 * 120 && train.speed() > 0.0; ++ticks) {
        stepTrain(train, net, kDt, scratch);
        for (const TrainVehicle& v : train.vehicles) minV = std::min(minV, v.v);
        REQUIRE(sane(train));
    }
    const double distance = net.worldPosition(train.vehicles[0].pos).x - x0;
    MESSAGE("cruise ", cruise, " km/h, stopped in ", distance, " m, ", ticks / 60.0, " s");
    CHECK(train.speed() == 0.0);
    CHECK(minV >= 0.0); // nobody rolls backwards while braking
    CHECK(distance > 10.0);
    CHECK(distance < 250.0);
}

TEST_CASE("train: brakes hold on a 20 per mille grade, released it rolls downhill") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {2000, 40, 0}), kGauge785);
    Train train = placeTrain(net, {0, 1000.0, 1}, freightTrain(10, true)); // front faces uphill
    for (TrainVehicle& v : train.vehicles) { // fully applied, valve in Lap
        v.air.pipe = 3.6;
        v.air.aux = 3.8;
        v.air.cylinder = 3.8;
        v.air.applying = true;
    }
    train.controls.air.valve = ValvePosition::Lap;
    TrainScratch scratch;
    const double s0 = train.vehicles[0].pos.s;
    for (int i = 0; i < 600; ++i) stepTrain(train, net, kDt, scratch);
    CHECK(train.vehicles[0].pos.s == doctest::Approx(s0).epsilon(1e-6));

    train.controls.air.valve = ValvePosition::Running; // triple valves release fully
    for (int i = 0; i < 60 * 30; ++i) stepTrain(train, net, kDt, scratch);
    CHECK(train.speed() < -1.0); // rolling back down
    CHECK(sane(train));
}

TEST_CASE("train: pushing into a buffer stop compresses buffers, nothing explodes") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {300, 0, 0}), kGauge785);
    Train train = placeTrain(net, {0, 250.0, 1}, freightTrain(8, false));
    train.controls = {8, 1, {}};
    TrainScratch scratch;
    bool hit = false;
    for (int i = 0; i < 60 * 60; ++i) {
        stepTrain(train, net, kDt, scratch);
        hit = hit || train.blocked;
        REQUIRE(sane(train));
    }
    CHECK(hit);
    CHECK(std::abs(train.vehicles[0].v) < 0.5);
}

TEST_CASE("train: pushing wagons against the track end, nobody runs into the stopped one") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {300, 0, 0}), kGauge785);
    Train train = placeTrain(net, {0, 250.0, 1}, freightTrain(4, false));
    train.controls = {8, -1, {}};
    TrainScratch scratch;
    bool hit = false;
    for (int i = 0; i < 60 * 120; ++i) {
        stepTrain(train, net, kDt, scratch);
        hit = hit || train.blocked;
    }
    REQUIRE(hit);
    const TrainVehicle& last = train.vehicles.back();
    CHECK(last.pos.s - last.def.length * 0.5 >= -0.01); // its end stays on the track
    for (std::size_t k = 0; k + 1 < train.vehicles.size(); ++k) {
        const TrainVehicle& a = train.vehicles[k];
        const TrainVehicle& b = train.vehicles[k + 1];
        CHECK(a.pos.s - b.pos.s >= (a.def.length + b.def.length) * 0.5 - 0.5);
        CHECK(std::abs(a.v) < 0.1);
    }
}

TEST_CASE("train: 20 trains x 30 wagons fit the tick budget") {
    TrackNetwork net;
    for (int t = 0; t < 20; ++t) {
        net.addSegment(CubicCurve::arcXZ({0, 0, t * 20.0}, 3000.0 + t, 0.0, 1.5), kGauge785);
    }
    std::vector<Train> trains;
    for (SegmentId t = 0; t < 20; ++t) {
        trains.push_back(placeTrain(net, {t, 1000.0, 1}, freightTrain(30, true)));
        trains.back().controls = {8, 1, {}};
    }
    TrainScratch scratch;
    const auto start = std::chrono::steady_clock::now();
    constexpr int kTicks = 300;
    for (int i = 0; i < kTicks; ++i) {
        for (Train& t : trains) stepTrain(t, net, kDt, scratch);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / kTicks;
    MESSAGE("20 x 31 vehicles: ", ms, " ms per tick");
    for (const Train& t : trains) CHECK(sane(t));
    CHECK(ms < 8.0); // Debug build bound; Release is far below the 2 ms budget
}

// ---------------- Air brake ----------------
namespace {
struct AirRig {
    TrackNetwork net;
    Train train;
    TrainScratch scratch;
    AirRig(bool standard, int wagons) {
        net.addSegment(CubicCurve::straight({0, 0, 0}, {3000, 0, 0}), standard ? kGauge1435 : kGauge785);
        std::vector<VehicleDef> defs{standard ? sm42() : lxd2()};
        for (int i = 0; i < wagons; ++i) defs.push_back(standard ? testWagon1435(true) : testWagon785(true));
        train = placeTrain(net, {0, 2500.0, 1}, defs);
        for (TrainVehicle& v : train.vehicles) {
            v.def.rollingResistance = 1e6; // keep the train standing
            if (v.def.diesel.present) startDieselInstantly(v.def.diesel, v.diesel);
        }
    }
    void run(double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) stepTrain(train, net, kDt, scratch);
    }
    const AirState& front() const { return train.vehicles.front().air; }
    const AirState& last() const { return train.vehicles.back().air; }
};
} // namespace

TEST_CASE("air: Oerlikon FV4a + ESt, first stage, full service, graduated release, release") {
    AirRig rig(true, 30);
    rig.run(5.0);
    CHECK(rig.last().cylinder < 0.05); // charged and released: nothing applies by itself
    rig.train.controls.air = {ValvePosition::Service, 0.0, 0.0}; // first stage
    rig.run(40.0);
    MESSAGE("first stage: pipe ", rig.front().pipe, " CH last ", rig.last().cylinder);
    CHECK(rig.front().pipe == doctest::Approx(4.5).epsilon(0.03));
    CHECK(rig.last().cylinder > 0.6);
    CHECK(rig.last().cylinder < 1.8);

    rig.train.controls.air.service = 1.0; // full service
    rig.run(60.0);
    MESSAGE("full service: pipe ", rig.front().pipe, " CH loco ", rig.front().cylinder, " CH last ", rig.last().cylinder);
    CHECK(rig.front().pipe == doctest::Approx(3.5).epsilon(0.03));
    CHECK(rig.last().cylinder == doctest::Approx(3.8).epsilon(0.05));

    rig.train.controls.air.service = 0.5; // graduated release: partly off, not all off
    rig.run(90.0);
    MESSAGE("graduated: CH last ", rig.last().cylinder);
    CHECK(rig.last().cylinder > 1.5);
    CHECK(rig.last().cylinder < 3.0);

    rig.train.controls.air.valve = ValvePosition::Running;
    rig.run(150.0);
    MESSAGE("released: CH last ", rig.last().cylinder, " ZP last ", rig.last().aux, " ZG ", rig.front().main);
    CHECK(rig.last().cylinder < 0.4);
    CHECK(rig.front().main > 5.5);
}

TEST_CASE("air: FV4a fill limited to ~6 bar; releaser frees only the loco") {
    for (const bool standard : {true, false}) {
        CAPTURE(standard);
        AirRig rig(standard, 10);
        rig.run(5.0);
        rig.train.controls.air = {ValvePosition::Fill, 0.0, 0.0};
        rig.run(10.0);
        MESSAGE("fill: pipe at loco ", rig.front().pipe);
        if (standard) CHECK(rig.front().pipe < 6.05);
        rig.train.controls.air = {ValvePosition::Service, 1.0, 0.0};
        rig.run(40.0);
        rig.train.controls.air.valve = ValvePosition::Lap;
        rig.run(5.0);
        CHECK(rig.front().cylinder > 1.0);
        rig.train.controls.air.releaser = true;
        rig.run(20.0);
        rig.train.controls.air.releaser = false;
        rig.run(5.0);
        MESSAGE("releaser: CH loco ", rig.front().cylinder, " CH last ", rig.last().cylinder);
        CHECK(rig.front().cylinder < 0.3);
        CHECK(rig.last().cylinder > 1.0);
    }
}

TEST_CASE("air: emergency propagates along the train; triple valve releases fully") {
    AirRig rig(false, 30);
    rig.train.controls.air.valve = ValvePosition::Emergency;
    double frontAt1 = -1.0, lastAt1 = -1.0;
    for (int i = 0; i < 60 * 30; ++i) {
        rig.run(1.0 / 60.0);
        const double t = i / 60.0;
        if (frontAt1 < 0 && rig.train.vehicles[1].air.cylinder > 1.0) frontAt1 = t;
        if (lastAt1 < 0 && rig.last().cylinder > 1.0) lastAt1 = t;
    }
    MESSAGE("emergency: 1 bar in wagon 1 after ", frontAt1, " s, last wagon after ", lastAt1, " s, CH last ",
            rig.last().cylinder);
    CHECK(frontAt1 >= 0.0);
    CHECK(lastAt1 > frontAt1);
    CHECK(lastAt1 < 15.0);
    CHECK(rig.last().cylinder > 3.4);

    // Fill for a few seconds (as a driver does), then Running: triple valves release completely.
    rig.train.controls.air.valve = ValvePosition::Fill;
    rig.run(8.0);
    rig.train.controls.air.valve = ValvePosition::Running;
    rig.run(120.0);
    CHECK(rig.last().cylinder < 0.2);
}

TEST_CASE("air: charging an empty 785 train from the compressor") {
    AirRig rig(false, 15);
    for (TrainVehicle& v : rig.train.vehicles) {
        const double main = v.air.main;
        v.air = {};
        v.air.main = main;
    }
    rig.run(600.0);
    MESSAGE("after 10 min: pipe last ", rig.last().pipe, " ZP last ", rig.last().aux, " ZG ", rig.front().main);
    CHECK(rig.last().pipe > 4.8);
    CHECK(rig.last().aux > 4.6);
    CHECK(rig.last().cylinder < 0.2);
}

// ---------------- Several trains: contact, coupling, uncoupling ----------------
#include "te/dyn/train_system.hpp"

namespace {
struct Yard {
    TrackNetwork net;
    TrainSystem sys;
    Driver driver;
    explicit Yard(bool cutFacesAway) {
        net.addSegment(CubicCurve::straight({0, 0, 0}, {1000, 0, 0}), kGauge785);
        const std::vector<VehicleDef> loco{lxd2()};
        driver.vehicle = sys.add(placeTrain(net, {0, 100.0, 1}, loco));
        std::vector<VehicleDef> cut{testWagon785(true), testWagon785(false), testWagon785(true)};
        // Cut standing 40 m ahead, oriented either way.
        sys.add(placeTrain(net, {0, cutFacesAway ? 170.0 : 140.0, static_cast<te::i8>(cutFacesAway ? 1 : -1)}, cut));
    }
    void run(double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) sys.step(net, kDt, {&driver, 1});
    }
    double locoX() const { return net.worldPosition(sys.findVehicle(driver.vehicle)->pos).x; }
};
} // namespace

TEST_CASE("trains: run into a cut, push it, couple, pull it, uncouple, leave it") {
    for (const bool facesAway : {true, false}) {
        CAPTURE(facesAway);
        Yard y(facesAway);
        REQUIRE(y.sys.trains().size() == 2);
        y.driver.controls = {3, 1, {}};
        bool merged = false;
        for (int i = 0; i < 60 * 60 && !merged; ++i) {
            y.run(kDt);
            merged = y.sys.trains().size() == 1;
        }
        REQUIRE(merged);
        const Train& t = y.sys.trains().front();
        REQUIRE(t.vehicles.size() == 4);
        for (const auto& v : t.vehicles) CHECK(std::isfinite(v.v));
        // The contact link is the only uncoupled one; couple it while the buffers touch.
        std::size_t contact = t.links.size();
        for (std::size_t j = 0; j < t.links.size(); ++j) {
            if (!t.links[j].coupled) contact = j;
        }
        REQUIRE(contact < t.links.size());
        const te::u32 contactVehicle = t.vehicles[contact].id;
        CHECK(y.sys.setCoupled(contactVehicle, true));

        // Stop with the loco's independent brake: the coupled cut stays with it.
        y.driver.controls = {0, 1, {ValvePosition::Running, 0.0, 1.0}};
        y.run(30.0);
        REQUIRE(y.sys.trains().size() == 1);
        CHECK(std::abs(y.sys.trains().front().speed()) < 0.05);

        // Pull back: the cut follows.
        y.driver.controls = {3, -1, {}};
        const double x0 = y.locoX();
        y.run(20.0);
        CHECK(y.locoX() < x0 - 10.0);
        CHECK(y.sys.trains().size() == 1);

        // Stop, uncouple, pull away: two trains again.
        y.driver.controls = {0, -1, {ValvePosition::Running, 0.0, 1.0}};
        y.run(20.0);
        CHECK(y.sys.setCoupled(contactVehicle, false));
        y.driver.controls = {3, -1, {}};
        y.run(15.0);
        CHECK(y.sys.trains().size() == 2);
        const Train* loco = y.sys.findTrain(y.driver.vehicle);
        REQUIRE(loco);
        CHECK(loco->vehicles.size() == 1);
    }
}

// ---------------- Vehicle files ----------------
#include "te/dyn/vehicle_io.hpp"

TEST_CASE("vehicle files: round trip of the built-ins, errors on typos") {
    for (const auto& [stem, def] : builtinVehicles()) {
        CAPTURE(stem);
        const auto parsed = parseVehicleDef(formatVehicleDef(def));
        REQUIRE(parsed.ok());
        const VehicleDef& p = parsed.value();
        CHECK(p.name == def.name);
        CHECK(p.label == def.label);
        CHECK(p.mass == doctest::Approx(def.mass));
        CHECK(p.maxSpeed == doctest::Approx(def.maxSpeed));
        CHECK(p.notches == def.notches);
        CHECK(p.air.driverValve == def.air.driverValve);
        CHECK(p.air.distributor == def.air.distributor);
        CHECK(p.air.independentBrake == def.air.independentBrake);
        CHECK(p.coupler.slack == doctest::Approx(def.coupler.slack));
        CHECK(p.coupler.damping == doctest::Approx(def.coupler.damping));
    }
    CHECK(parseVehicleDef("mass_t = 32\nbrake_notches = 5\n").value().brakeNotches == 5);
    CHECK_FALSE(parseVehicleDef("mass_t = 32\nmas_t = 3\n").ok());
    CHECK_FALSE(parseVehicleDef("mass_t = abc\n").ok());
    CHECK_FALSE(parseVehicleDef("air.driver_valve = oerlikon\n").ok());
    const auto minimal = parseVehicleDef("# wagon\nname = x\nmass_t = 12.5\nlength_m = 9\naxle_base_m = 5\n");
    REQUIRE(minimal.ok());
    CHECK(minimal.value().mass == doctest::Approx(12500.0));
}

TEST_CASE("trains: hoses and end cocks; parting with hoses joined tears them (emergency)") {
    Yard y(true);
    y.driver.controls = {2, 1, {}};
    for (int i = 0; i < 60 * 60 && y.sys.trains().size() > 1; ++i) y.run(kDt);
    REQUIRE(y.sys.trains().size() == 1);
    const Train& t = y.sys.trains().front();
    std::size_t contact = 0;
    for (std::size_t j = 0; j < t.links.size(); ++j) {
        if (!t.links[j].coupled) contact = j;
    }
    const te::u32 a = t.vehicles[contact].id, b = t.vehicles[contact + 1].id;
    CHECK_FALSE(y.sys.setHoses(a, true)); // not coupled yet
    REQUIRE(y.sys.setCoupled(a, true));
    REQUIRE(y.sys.setHoses(a, true));
    y.sys.setCock(a, true, true);
    y.sys.setCock(b, false, true);
    y.driver.controls = {0, 1, {ValvePosition::Running, 0.0, 1.0}};
    y.run(40.0);
    const Train& joined = y.sys.trains().front();
    for (const auto& v : joined.vehicles) CHECK(v.air.cylinder < 0.3); // one pipe, all released
    CHECK(joined.vehicles.front().air.pipe > 4.8);
    CHECK(joined.vehicles.back().air.pipe > 4.8);

    // Uncouple without closing cocks / parting hoses, then pull away: the hoses tear.
    REQUIRE(y.sys.setCoupled(a, false));
    y.driver.controls = {3, -1, {}};
    y.run(10.0);
    REQUIRE(y.sys.trains().size() == 2);
    for (const Train& part : y.sys.trains()) {
        for (const auto& v : part.vehicles) {
            if (v.def.air.distributor != Distributor::None) CHECK(v.air.cylinder > 1.0);
        }
    }
}

TEST_CASE("hand brake holds a wagon on a grade, released it rolls") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {1000, -20, 0}), kGauge785); // 2 % down
    Train t = placeTrain(net, {0, 500.0, 1}, std::vector<VehicleDef>{testWagon785(false)});
    t.vehicles[0].handbrakeOn = true;
    t.vehicles[0].handbrake = 1.0;
    TrainScratch scratch;
    for (int i = 0; i < 60 * 30; ++i) stepTrain(t, net, kDt, scratch);
    CHECK(std::abs(t.speed()) < 0.01);
    t.vehicles[0].handbrakeOn = false;
    for (int i = 0; i < 60 * 30; ++i) stepTrain(t, net, kDt, scratch);
    CHECK(std::abs(t.speed()) > 1.0);
}

TEST_CASE("slip: wet rail spins the wheels at full notch, easing off regains grip, sand helps") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {2000, 0, 0}), kGauge1435);
    const VehicleDef sm = sm42();
    const double weight = sm.adhesionMass * kGravity;
    TrainScratch scratch;
    {
        Train t = placeTrain(net, {0, 500.0, 1}, std::vector<VehicleDef>{sm});
        startDieselInstantly(sm.diesel, t.vehicles[0].diesel);
        t.vehicles[0].diesel.rpm = sm.diesel.maxRpm;
        t.controls.notch = sm.notches;
        t.controls.reverser = 1;
        stepTrain(t, net, kDt, scratch, nullptr, 1.0); // dry: rated effort, no slip
        CHECK_FALSE(t.vehicles[0].slipping);
        stepTrain(t, net, kDt, scratch, nullptr, 0.6); // wet
        CHECK(t.vehicles[0].slipping);
        CHECK(t.vehicles[0].tractiveForce == doctest::Approx(0.7 * 0.6 * sm.adhesion * weight).epsilon(0.01));
        t.controls.notch = 4;
        stepTrain(t, net, kDt, scratch, nullptr, 0.6);
        CHECK_FALSE(t.vehicles[0].slipping);
    }
    for (const bool sand : {false, true}) {
        CAPTURE(sand);
        Train t = placeTrain(net, {0, 500.0, 1}, std::vector<VehicleDef>{sm});
        startDieselInstantly(sm.diesel, t.vehicles[0].diesel);
        t.vehicles[0].diesel.rpm = sm.diesel.maxRpm;
        t.controls.notch = 8;
        t.controls.reverser = 1;
        t.controls.sand = sand;
        stepTrain(t, net, kDt, scratch, nullptr, 0.6);
        CHECK(t.vehicles[0].slipping == !sand);
    }
}

TEST_CASE("devices: antislip holds the grip, current limit, brake profile and heating power") {
    const auto parsed = parseVehicleDef("mass_t = 32\ndevice = heating h_sw power_kw=440 scale=0.5\n");
    REQUIRE(parsed.ok());
    CHECK(parsed.value().devices[0].powerKw == doctest::Approx(440.0));
    CHECK(parsed.value().devices[0].scale == doctest::Approx(0.5));
    const auto again = parseVehicleDef(formatVehicleDef(parsed.value()));
    REQUIRE(again.ok());
    CHECK(again.value().devices[0].powerKw == doctest::Approx(440.0));
    CHECK(again.value().devices[0].scale == doctest::Approx(0.5));

    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {2000, 0, 0}), kGauge1435);
    VehicleDef sm = sm42();
    const auto device = [](const char* type, int index, double scale, double kw) {
        DeviceDef d;
        d.type = type;
        d.control = type;
        d.controlIndex = index;
        d.needsBattery = false;
        d.scale = scale;
        d.powerKw = kw;
        return d;
    };
    sm.devices = {device("antislip", 0, 1.0, 0.0), device("maxcurrent", 1, 0.5, 0.0), device("brakeprofile", 2, 0.8, 0.0),
                  device("heating", 3, 1.0, 100.0), device("radio", 4, 1.0, 0.0), device("radiostop", 5, 1.0, 0.0)};
    const double grip = 0.6 * sm.adhesion * sm.adhesionMass * kGravity;
    TrainScratch scratch;
    const auto make = [&](std::size_t vehicles) {
        Train t = placeTrain(net, {0, 500.0, 1}, std::vector<VehicleDef>(vehicles, sm));
        startDieselInstantly(sm.diesel, t.vehicles[0].diesel);
        t.vehicles[0].diesel.rpm = sm.diesel.maxRpm;
        t.controls.notch = sm.notches;
        t.controls.reverser = 1;
        return t;
    };
    Train t = make(1);
    stepTrain(t, net, kDt, scratch, nullptr, 0.6);
    CHECK(t.vehicles[0].slipping);
    CHECK_FALSE(t.vehicles[0].antislip);
    t.vehicles[0].cabExtra[0] = 1.f;
    stepTrain(t, net, kDt, scratch, nullptr, 0.6);
    CHECK(t.vehicles[0].antislip);
    CHECK_FALSE(t.vehicles[0].slipping);
    CHECK(t.vehicles[0].tractiveForce == doctest::Approx(grip).epsilon(0.01));
    CHECK(t.vehicles[0].auxPower == doctest::Approx(0.0));

    t.vehicles[0].cabExtra[1] = 1.f;
    t.vehicles[0].cabExtra[2] = 1.f;
    stepTrain(t, net, kDt, scratch, nullptr, 0.6);
    CHECK(t.vehicles[0].forceLimit == doctest::Approx(0.5));
    CHECK(t.vehicles[0].brakeScale == doctest::Approx(0.8));
    CHECK(t.vehicles[0].tractiveForce < 0.51 * sm.maxTractiveForce);

    Train two = make(2);
    two.vehicles[0].cabExtra[3] = 1.f;
    stepTrain(two, net, kDt, scratch, nullptr, 1.0);
    CHECK(two.vehicles[0].auxPower == doctest::Approx(100000.0));
    Train radio = make(1);
    radio.vehicles[0].v = 5.0;
    radio.vehicles[0].cabExtra[5] = 1.f;
    stepTrain(radio, net, kDt, scratch, nullptr, 1.0);
    CHECK_FALSE(radio.vehicles[0].radioStop);
    radio.vehicles[0].cabExtra[4] = 1.f;
    stepTrain(radio, net, kDt, scratch, nullptr, 1.0);
    CHECK(radio.vehicles[0].radioOn);
    CHECK(radio.vehicles[0].radioStop);
    radio.vehicles[0].cabExtra[5] = 0.f;
    stepTrain(radio, net, kDt, scratch, nullptr, 1.0);
    CHECK(radio.vehicles[0].radioStop);
    radio.vehicles[0].v = 0.0;
    stepTrain(radio, net, kDt, scratch, nullptr, 1.0);
    CHECK_FALSE(radio.vehicles[0].radioStop);
    Train alone = make(1);
    alone.vehicles[0].cabExtra[3] = 1.f;
    stepTrain(alone, net, kDt, scratch, nullptr, 1.0);
    CHECK(alone.vehicles[0].auxPower == doctest::Approx(0.0));
}

TEST_CASE("cab keys: Polish labels and devices derived from control names") {
    using namespace te::dyn;
    CHECK(cabLabel("fuse_bt") == "Bezpiecznik nadmiarowy (reset)");
    CHECK(cabLabel("RadioStop_sw") == "RADIOSTOP");
    CHECK(cabLabel("universal7") == "Uniwersalny 7");
    CHECK(cabLabel("i-radio") == "Kontrolka: Radio");
    CHECK(cabLabel("some_odd_sw") == "Some odd");
    const std::vector<std::string> names{"motorblowersfront_sw", "i-motorblowers", "motorblowersrear_sw", "motorblowersalloff_sw", "whistle_bt",
                                         "antislip_bt", "brakeprofileg_sw", "radio_sw", "i-radio", "fuse_bt"};
    DeviceDef explicitBlower;
    explicitBlower.type = "blower";
    explicitBlower.control = "motorblowersrear_sw";
    const auto devices = autoDevices(names, {explicitBlower});
    const auto type = [&](const char* control) -> const DeviceDef* {
        for (const DeviceDef& d : devices) {
            if (d.control == control) return &d;
        }
        return nullptr;
    };
    REQUIRE(type("motorblowersfront_sw"));
    CHECK(type("motorblowersfront_sw")->lamp == "i-motorblowers");
    CHECK(type("motorblowersfront_sw")->needsRunning);
    CHECK(type("motorblowersrear_sw") == nullptr);
    REQUIRE(type("motorblowersalloff_sw"));
    CHECK(type("motorblowersalloff_sw")->type == "blowersoff");
    REQUIRE(type("whistle_bt"));
    CHECK(type("whistle_bt")->type == "hornhigh");
    REQUIRE(type("antislip_bt"));
    REQUIRE(type("brakeprofileg_sw"));
    CHECK(type("brakeprofileg_sw")->scale == doctest::Approx(0.85));
    REQUIRE(type("radio_sw"));
    CHECK(type("radio_sw")->lamp == "i-radio");
    CHECK(type("fuse_bt") == nullptr);
}

TEST_CASE("skid: a hand-braked empty wagon slides on leaves and stops later than on dry rail") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {1000, 0, 0}), kGauge785);
    double stop[2] = {};
    for (const int leaves : {0, 1}) {
        Train t = placeTrain(net, {0, 100.0, 1}, std::vector<VehicleDef>{testWagon785(false)});
        t.vehicles[0].v = 5.0;
        t.vehicles[0].handbrakeOn = true;
        t.vehicles[0].handbrake = 1.0;
        TrainScratch scratch;
        const double x0 = net.worldPosition(t.vehicles[0].pos).x;
        stepTrain(t, net, kDt, scratch, nullptr, leaves ? 0.3 : 1.0);
        CHECK(t.vehicles[0].skidding == (leaves == 1));
        for (int i = 0; i < 60 * 30; ++i) stepTrain(t, net, kDt, scratch, nullptr, leaves ? 0.3 : 1.0);
        CHECK(std::abs(t.speed()) < 0.01);
        CHECK_FALSE(t.vehicles[0].skidding);
        stop[leaves] = net.worldPosition(t.vehicles[0].pos).x - x0;
    }
    CHECK(stop[1] > 1.5 * stop[0]);
}

TEST_CASE("WLs150: rigid frame, hauls wagons with hand brakes only, stops on its independent brake") {
    const VehicleDef w = wls150();
    CHECK(w.rigidFrame);
    CHECK(w.axles == 3);
    CHECK(w.air.driverValve == DriverValve::None);
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {3000, 0, 0}), kGauge785);
    std::vector<VehicleDef> defs{w};
    for (int i = 0; i < 3; ++i) {
        defs.push_back(testWagon785(true));
        defs.back().air.distributor = Distributor::None;
    }
    Train t = placeTrain(net, {0, 300.0, 1}, defs);
    REQUIRE(t.vehicles.size() == 4);
    t.controls.notch = w.notches;
    t.controls.reverser = 1;
    TrainScratch scratch;
    for (int i = 0; i < 60 * 120; ++i) {
        stepTrain(t, net, kDt, scratch);
        REQUIRE(sane(t));
    }
    CHECK_FALSE(t.vehicles[0].slipping);
    CHECK(t.speed() > 2.0);
    CHECK(t.speed() < w.maxSpeed + 0.1);
    for (const TrainVehicle& v : t.vehicles) CHECK(v.brake == 0.0); // wagons have no air brake
    t.controls.notch = 0;
    t.controls.air.independent = 1.0;
    for (int i = 0; i < 60 * 120; ++i) stepTrain(t, net, kDt, scratch);
    CHECK(std::abs(t.speed()) < 0.01);
}

TEST_CASE("train: generator excitation lag and the engine power curve soften a light diesel's start") {
    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {3000, 0, 0}), 1.435);
    auto speedAfter = [&](bool soft, double seconds) {
        VehicleDef d = sm42();
        if (soft) {
            d.diesel.excitationUpS = 5.0;
            d.diesel.excitationDownS = 1.0;
            d.diesel.powerExponent = 2.0;
            d.diesel.hyperbolaSpeed = 7.0 / 3.6;
        }
        const std::vector<VehicleDef> defs{d};
        Train train = placeTrain(net, {0, 500.0, 1}, defs);
        REQUIRE(train.vehicles.size() == 1);
        startDieselInstantly(train.vehicles[0].def.diesel, train.vehicles[0].diesel);
        train.cab = train.vehicles[0].id;
        train.controls = {d.notches, 1, {}};
        TrainScratch scratch;
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) stepTrain(train, net, kDt, scratch);
        return train.speed();
    };
    const double hard = speedAfter(false, 3.0), soft = speedAfter(true, 3.0);
    MESSAGE("light SM42 after 3 s at full notch: " << hard * 3.6 << " km/h before, " << soft * 3.6 << " km/h now");
    CHECK(soft < 0.6 * hard);
    CHECK(soft > 0.5);
}

TEST_CASE("fiz import: SM42-like loco and an empty wagon") {
    const char* loco = "Param. Category=train M=74000 Vmax=90 PWR=590 SandCap=300\n"
                       "Dimensions: L=14.24 H=4.285 W=3.170 Cx=0.2\n"
                       "Wheels: D=1.100 Tw=1.435 Axle=Bo'Bo' Ad=2.6 Bd=7.524 // comment\n"
                       "Brake: BrakeValve=LSt MBF=85.0 MaxBP=4.0 MinCP=7.0 MaxCP=8.0\n"
                       "Cntrl. BrakeSystem=Pneumatic LocalBrake=PneumaticBrake MCPN=11 BrakeHandle=FV4a ManualBrake=Yes\n"
                       "Engine: EngineType=DumbDE Ftmax=228000\n";
    auto l = te::dyn::vehicleDefFromFizText(loco);
    REQUIRE(l);
    CHECK(l.value().mass == doctest::Approx(74000.0));
    CHECK(l.value().axles == 4);
    CHECK_FALSE(l.value().rigidFrame);
    CHECK(l.value().axleBase == doctest::Approx(7.524));
    CHECK(l.value().notches == 11);
    CHECK(l.value().maxTractiveForce == doctest::Approx(228000.0));
    CHECK(l.value().maxBrakeForce == doctest::Approx(85000.0));
    CHECK(l.value().air.driverValve == te::dyn::DriverValve::OerlikonFV4a);
    CHECK(l.value().air.independentBrake);
    CHECK(l.value().diesel.present);
    const char* wagon = "Param. Category=train M=20500 Vmax=100\n"
                        "Dimensions: L=14.040 H=3.235 W=3.04 Cx=0.1\n"
                        "Wheels: D=0.92 Tw=1.435 Axle=2'2' Ad=2 Bd=8.5\n"
                        "Brake: BrakeValve=ESt3AL2HBG300 MBF=144 MaxBP=3.8 TareMaxBP=1.3\n"
                        "Cntrl. BrakeSystem=Pneumatic LocalBrake=ManualBrake BrakeDelays=GP\n";
    auto w = te::dyn::vehicleDefFromFizText(wagon);
    REQUIRE(w);
    CHECK(w.value().axles == 4);
    CHECK(w.value().maxTractiveForce == 0.0);
    CHECK(w.value().maxBrakeForce == doctest::Approx(144000.0 * 1.3 / 3.8));
    CHECK(w.value().handBrakeForce > 0.0);
    CHECK(w.value().air.distributor == te::dyn::Distributor::OerlikonESt);
    CHECK(w.value().air.driverValve == te::dyn::DriverValve::None);
    CHECK(l.value().air.maxCylinder == doctest::Approx(4.0));
    CHECK(w.value().air.maxCylinder == doctest::Approx(1.3));
    const char* coach = "Param. Category=train M=42200 Vmax=120\n"
                        "Dimensions: L=26.8 H=4.6 W=2.8 Cx=0.1\n"
                        "Wheels: D=0.92 Tw=1.435 Axle=2'2' Bd=19\n"
                        "Brake: BrakeValve=KE MBF=15 MaxBP=3.8 TareMaxBP=2.3 BCN=12 BCR=0.127 BCM=1.5\n"
                        "Cntrl. BrakeSystem=Pneumatic\n";
    auto c = te::dyn::vehicleDefFromFizText(coach);
    REQUIRE(c);
    CHECK(c.value().air.maxCylinder == doctest::Approx(2.3));
    CHECK(c.value().maxBrakeForce == doctest::Approx(0.15 * 12 * 3.14159265 * 0.127 * 0.127 * 2.3e5 * 1.5));
    CHECK(c.value().air.distributor == te::dyn::Distributor::OerlikonESt);
    const char* coal = "Param. Category=train M=21200 Vmax=120\n"
                       "Dimensions: L=14.0 H=3.2 W=3.0 Cx=0.1\n"
                       "Wheels: D=0.92 Tw=1.435 Axle=2'2' Bd=8.7\n"
                       "Brake: BrakeValve=ESt3 MBF=144 MaxBP=3.8 BCN=1 BCR=0.2032 BCMlo=3.43 BCMHi=12.00 BRE=0.83\n"
                       "Cntrl. BrakeSystem=Pneumatic\n";
    auto k = te::dyn::vehicleDefFromFizText(coal);
    REQUIRE(k);
    CHECK(k.value().maxBrakeForce == doctest::Approx(0.15 * 3.14159265 * 0.2032 * 0.2032 * 3.8e5 * 3.43 * 0.83));
}

TEST_CASE("devices: .veh lines round trip and motor blowers change the motor heating") {
    using namespace te::dyn;
    const auto parsed = parseVehicleDef("mass_t = 32\ndevice = blower fan_sw lamp=i-fan needs=battery\ndevice = heating heat_sw needs=battery,running\n");
    REQUIRE(parsed.ok());
    REQUIRE(parsed.value().devices.size() == 2);
    CHECK(parsed.value().devices[0].lamp == "i-fan");
    CHECK(parsed.value().devices[0].needsBattery);
    CHECK_FALSE(parsed.value().devices[0].needsRunning);
    CHECK(parsed.value().devices[1].needsRunning);
    const auto again = parseVehicleDef(formatVehicleDef(parsed.value()));
    REQUIRE(again.ok());
    CHECK(again.value().devices.size() == 2);
    CHECK(again.value().devices[1].control == "heat_sw");
    CHECK_FALSE(parseVehicleDef("mass_t = 32\ndevice = blower\n").ok());
    CHECK_FALSE(parseVehicleDef("mass_t = 32\ndevice = blower a b=c\n").ok());

    DieselDef d;
    d.present = true;
    DieselState with = initialDieselState(d);
    startDieselInstantly(d, with);
    DieselState without = with;
    without.motorBlowers = false;
    for (int i = 0; i < 60 * 600; ++i) {
        stepDiesel(d, with, 0.8, 1.0, 0.8, 0.5, 1.0 / 60.0);
        stepDiesel(d, without, 0.8, 1.0, 0.8, 0.5, 1.0 / 60.0);
    }
    CHECK(without.motorTemp > with.motorTemp + 5.0);
}
