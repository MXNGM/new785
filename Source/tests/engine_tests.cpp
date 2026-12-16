#include "te/dyn/diesel_electric.hpp"
#include "te/dyn/engine_def.hpp"
#include "te/dyn/train.hpp"
#include "te/world/scenario_file.hpp"

#include <doctest/doctest.h>

using namespace te::dyn;

TEST_CASE("engine: parse a valid .785.eng") {
    auto r = parseEngineDef("# test\nname = T - X\nmaker = Me\nsounds = pack\ndiesel.max_rpm = 900\n");
    REQUIRE(r.ok());
    CHECK(r.value().name == "T - X");
    CHECK(r.value().maker == "Me");
    CHECK(r.value().sounds == "pack");
}

TEST_CASE("engine: errors carry the line number") {
    auto unknown = parseEngineDef("name = A\ndiesel.no_such_key = 1\n");
    REQUIRE_FALSE(unknown.ok());
    CHECK(unknown.error().message.find("line 2") != std::string::npos);
    auto notEngine = parseEngineDef("name = A\n\nmass_t = 5\n");
    REQUIRE_FALSE(notEngine.ok());
    CHECK(notEngine.error().message.find("line 3") != std::string::npos);
    auto noEquals = parseEngineDef("name = A\nbroken line\n");
    REQUIRE_FALSE(noEquals.ok());
    CHECK(noEquals.error().message.find("line 2") != std::string::npos);
    CHECK_FALSE(parseEngineDef("maker = Me\n").ok());
}

TEST_CASE("engine: applyEngine overrides diesel values and clears engineless") {
    VehicleDef v = sm42();
    v.diesel.engineless = true;
    auto e = parseEngineDef("name = T - X\ndiesel.max_rpm = 750\ndiesel.idle_rpm = 300\n");
    REQUIRE(e.ok());
    REQUIRE(applyEngine(v, e.value()).ok());
    CHECK(v.diesel.maxRpm == doctest::Approx(750.0));
    CHECK(v.diesel.idleRpm == doctest::Approx(300.0));
    CHECK_FALSE(v.diesel.engineless);
    CHECK(v.engineName == "T - X");
    VehicleDef wagon;
    CHECK_FALSE(applyEngine(wagon, e.value()).ok());
}

TEST_CASE("engine: rail power follows the chosen engine and is capped by the generator") {
    VehicleDef v = sm42();
    const double original = v.maxPower;
    auto e = parseEngineDef("name = P - X\ninfo.power_kw = 1000\n");
    auto g = parseEngineDef("name = G - X\ninfo.power_kw = 700\n", ComponentKind::Generator);
    REQUIRE(e.ok());
    REQUIRE(g.ok());
    REQUIRE(applyEngine(v, e.value()).ok());
    CHECK(v.maxPower == doctest::Approx(800000.0));
    REQUIRE(applyGenerator(v, g.value()).ok());
    CHECK(v.maxPower == doctest::Approx(560000.0));
    VehicleDef keep = sm42();
    auto plain = parseEngineDef("name = N - X\n");
    REQUIRE(applyEngine(keep, plain.value()).ok());
    CHECK(keep.maxPower == doctest::Approx(original));
}

TEST_CASE("traction motor: parse, apply, rail power cap and warnings") {
    auto m = parseEngineDef("name = M - X\ndiesel.motor_rise_k = 90\ninfo.power_kw = 100\ninfo.max_voltage_v = 600\n", ComponentKind::TractionMotor);
    REQUIRE(m.ok());
    CHECK_FALSE(parseEngineDef("name = M - X\ndiesel.max_rpm = 700\n", ComponentKind::TractionMotor).ok());
    CHECK_FALSE(parseEngineDef("name = E - X\ndiesel.motor_rise_k = 90\n", ComponentKind::Engine).ok());
    VehicleDef v = sm42();
    const double before = v.maxPower;
    REQUIRE(applyTractionMotor(v, m.value()).ok());
    CHECK(v.motorName == "M - X");
    CHECK(v.diesel.motorRise == doctest::Approx(90.0));
    CHECK(v.maxPower == doctest::Approx(std::min(before, 4 * 100.0 * 1000.0 * 0.9)));
    auto g = parseEngineDef("name = G - X\ninfo.voltage_v = 356/800\n", ComponentKind::Generator);
    REQUIRE(g.ok());
    CHECK(tractionMotorWarning(v, nullptr, &g.value(), m.value()).find("napiecie") != std::string::npos);
    CHECK(infoMaxNumber(g.value(), "info.voltage_v") == doctest::Approx(800.0));
}

TEST_CASE("engine: a big rpm difference gives a warning, not an error") {
    const VehicleDef v = sm42();
    auto fits = parseEngineDef("name = A\ndiesel.max_rpm = 1000\n");
    auto odd = parseEngineDef("name = B\ndiesel.max_rpm = 1500\n");
    REQUIRE(fits.ok());
    REQUIRE(odd.ok());
    CHECK(engineWarning(v, fits.value()).empty());
    CHECK_FALSE(engineWarning(v, odd.value()).empty());
}

TEST_CASE("engine: an engineless diesel cannot start") {
    DieselDef d = sm42().diesel;
    d.engineless = true;
    DieselState s = initialDieselState(d);
    s.batteryOn = s.fuelPumpOn = s.oilPumpOn = true;
    s.starterHeld = true;
    for (int i = 0; i < 600; ++i) stepDiesel(d, s, 0.0, 0.0, 0.0, 0.0, 1.0 / 60.0);
    CHECK_FALSE(s.running);
    DieselState instant = initialDieselState(d);
    startDieselInstantly(d, instant);
    CHECK_FALSE(instant.running);
}

TEST_CASE("scenario: engines per vehicle round trip") {
    te::world::Scenario s;
    s.station = "bedzin";
    te::world::ScenarioConsist c;
    c.front = {1, 5.0, 1};
    c.vehicles = {"sm42", "eaos"};
    c.skins = {"6d-099", ""};
    c.engines = {"a8C22 - SM42", ""};
    c.player = true;
    s.consists = {c};
    auto r = te::world::parseScenario(te::world::formatScenario(s));
    REQUIRE(r.ok());
    REQUIRE(r.value().consists.size() == 1);
    CHECK(r.value().consists[0].engines[0] == "a8C22 - SM42");
    CHECK(r.value().consists[0].skins[0] == "6d-099");
    CHECK(r.value().consists[0].vehicles[1] == "eaos");
}

TEST_CASE("scenario: traction motor, generator and gearbox per vehicle round trip") {
    te::world::Scenario s;
    s.station = "bedzin";
    te::world::ScenarioConsist c;
    c.front = {1, 5.0, 1};
    c.vehicles = {"sm42", "eaos"};
    c.generators = {"LSPa-740 - SM42", ""};
    c.gearboxes = {"G - X", ""};
    c.tractionMotors = {"LSa-430 - SM42", ""};
    c.player = true;
    s.consists = {c};
    auto r = te::world::parseScenario(te::world::formatScenario(s));
    REQUIRE(r.ok());
    CHECK(r.value().consists[0].tractionMotors[0] == "LSa-430 - SM42");
    CHECK(r.value().consists[0].gearboxes[0] == "G - X");
    CHECK(r.value().consists[0].generators[0] == "LSPa-740 - SM42");
    CHECK(r.value().consists[0].tractionMotors[1].empty());
}

#include "te/dyn/air_brake.hpp"
#include "te/dyn/vehicle_io.hpp"

TEST_CASE("pneumatics: format and parse the air condition") {
    AirCondition c;
    c.padWear = 0.3;
    c.main = 0.95;
    c.auxL = 150.0;
    const std::string text = formatAirCondition(c);
    const AirCondition back = parseAirCondition(text);
    CHECK(back.padWear == doctest::Approx(0.3));
    CHECK(back.main == doctest::Approx(0.95));
    CHECK(back.auxL == doctest::Approx(150.0));
    CHECK(back.pipe == doctest::Approx(1.0));
    CHECK(formatAirCondition(AirCondition{}).empty());
}

TEST_CASE("pneumatics: worn pads give less braking force") {
    CHECK(padFactor(0.0) == doctest::Approx(1.0));
    CHECK(padFactor(1.0) < padFactor(0.5));
    CHECK(padFactor(1.0) > 0.0);
}

TEST_CASE("pneumatics: applyAirCondition sets wear, tightness and volumes") {
    VehicleDef v = sm42();
    REQUIRE(applyAirCondition(v, "air.pad_wear=0.4,air.main_tightness=0.95,air.main_l=500").ok());
    CHECK(v.air.padWear == doctest::Approx(0.4));
    CHECK(v.air.mainTightness == doctest::Approx(0.95));
    CHECK(v.air.mainVolume == doctest::Approx(500.0));
    REQUIRE(applyAirCondition(v, "air.cylinder_tightness=0.2").ok());
    CHECK(v.air.cylinderTightness == doctest::Approx(0.2));
}

TEST_CASE("pneumatics: a leaking main reservoir loses pressure, a tight one holds it") {
    auto pressureAfter = [](double tightness) {
        VehicleDef v = sm42();
        v.air.mainTightness = tightness;
        v.air.compressorRate = 0.0;
        AirState s = chargedAir(v.air);
        AirVehicle av;
        av.def = &v.air;
        av.state = &s;
        av.length = v.length;
        av.cab = true;
        std::vector<AirVehicle> train{av};
        std::vector<double> scratch;
        for (int i = 0; i < 300; ++i) stepAirBrakes(train, AirControls{}, 1.0 / 60.0, scratch);
        return s.main;
    };
    CHECK(pressureAfter(1.0) > pressureAfter(0.95));
}

TEST_CASE("pneumatics: scenario round trip keeps the air condition") {
    te::world::Scenario s;
    s.station = "bedzin";
    te::world::ScenarioConsist c;
    c.front = {1, 5.0, 1};
    c.vehicles = {"sm42"};
    c.engines = {"a8C22 - SM42"};
    c.air = {"air.pad_wear=0.3,air.main_l=900"};
    c.player = true;
    s.consists = {c};
    auto r = te::world::parseScenario(te::world::formatScenario(s));
    REQUIRE(r.ok());
    CHECK(r.value().consists[0].air[0] == "air.pad_wear=0.3,air.main_l=900");
    CHECK(r.value().consists[0].engines[0] == "a8C22 - SM42");
}

TEST_CASE("components: generator and gearbox files accept only their own keys") {
    auto gen = parseEngineDef("name = G\ndiesel.excitation_up_s = 3\ndiesel.hyperbola_speed_ms = 2\n", ComponentKind::Generator);
    REQUIRE(gen.ok());
    CHECK_FALSE(parseEngineDef("name = G\ndiesel.max_rpm = 900\n", ComponentKind::Generator).ok());
    CHECK_FALSE(parseEngineDef("name = E\ndiesel.excitation_up_s = 3\n", ComponentKind::Engine).ok());
    CHECK(parseEngineDef("name = B\nmaker = X\n", ComponentKind::Gearbox).ok());
    CHECK_FALSE(parseEngineDef("name = B\nratio = 3\n", ComponentKind::Gearbox).ok());
    VehicleDef v = sm42();
    REQUIRE(applyGenerator(v, gen.value()).ok());
    CHECK(v.diesel.excitationUpS == doctest::Approx(3.0));
    CHECK(v.diesel.hyperbolaSpeed == doctest::Approx(2.0));
    CHECK(v.generatorName == "G");
}

TEST_CASE("components: scenario keeps generator and gearbox names") {
    te::world::Scenario s;
    s.station = "bedzin";
    te::world::ScenarioConsist c;
    c.front = {1, 5.0, 1};
    c.vehicles = {"sm42"};
    c.engines = {"a8C22 - SM42"};
    c.generators = {"LSPa-740 - SM42"};
    c.gearboxes = {"Box 1"};
    c.air = {"air.pad_wear=0.3"};
    c.player = true;
    s.consists = {c};
    auto r = te::world::parseScenario(te::world::formatScenario(s));
    REQUIRE(r.ok());
    const auto& p = r.value().consists[0];
    CHECK(p.vehicles[0] == "sm42");
    CHECK(p.engines[0] == "a8C22 - SM42");
    CHECK(p.generators[0] == "LSPa-740 - SM42");
    CHECK(p.gearboxes[0] == "Box 1");
    CHECK(p.air[0] == "air.pad_wear=0.3");
}

TEST_CASE("components: info keys are data only and generator warnings compare rpm and power") {
    auto e = parseEngineDef("name = E\ninfo.power_kw = 1000\ndiesel.max_rpm = 1000\n");
    auto g = parseEngineDef("name = G\ninfo.rated_rpm = 1500\ninfo.power_kw = 500\n", ComponentKind::Generator);
    REQUIRE(e.ok());
    REQUIRE(g.ok());
    CHECK(infoNumber(e.value(), "info.power_kw") == doctest::Approx(1000.0));
    VehicleDef v = sm42();
    VehicleDef applied = v;
    REQUIRE(applyEngine(applied, e.value()).ok());
    CHECK(applied.diesel.maxRpm == doctest::Approx(1000.0));
    CHECK_FALSE(generatorWarning(v, &e.value(), g.value()).empty());
    auto fine = parseEngineDef("name = G2\ninfo.rated_rpm = 1000\ninfo.power_kw = 1000\n", ComponentKind::Generator);
    REQUIRE(fine.ok());
    CHECK(generatorWarning(v, &e.value(), fine.value()).empty());
}
