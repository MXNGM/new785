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
