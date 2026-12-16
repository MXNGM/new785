#include "te/world/scenario_file.hpp"

#include <doctest/doctest.h>

using namespace te::world;

TEST_CASE("scenario: format and parse round trip") {
    Scenario s;
    s.station = "bedzin";
    ScenarioConsist a;
    a.front = {3, 12.5, -1};
    a.vehicles = {"sm42", "eaos", "eaos"};
    a.player = true;
    ScenarioConsist b;
    b.front = {7, 40.0, 1};
    b.vehicles = {"eaos"};
    b.handbrake = true;
    s.consists = {a, b};

    auto r = parseScenario(formatScenario(s));
    REQUIRE(r.ok());
    const Scenario& p = r.value();
    CHECK(p.station == "bedzin");
    REQUIRE(p.consists.size() == 2);
    CHECK(p.consists[0].front.segment == 3);
    CHECK(p.consists[0].front.s == doctest::Approx(12.5));
    CHECK(p.consists[0].front.direction == -1);
    CHECK(p.consists[0].vehicles == std::vector<std::string>{"sm42", "eaos", "eaos"});
    CHECK(p.consists[0].player);
    CHECK_FALSE(p.consists[0].handbrake);
    CHECK(p.consists[1].front.segment == 7);
    CHECK(p.consists[1].front.direction == 1);
    CHECK_FALSE(p.consists[1].player);
    CHECK(p.consists[1].handbrake);
}

TEST_CASE("scenario: comments and blank lines are skipped") {
    auto r = parseScenario("# test\n\nscenario 1\nstation x\n# c\nconsist 0 1 1\nv a b\n");
    REQUIRE(r.ok());
    CHECK(r.value().consists.size() == 1);
    CHECK(r.value().consists[0].vehicles.size() == 2);
}

TEST_CASE("scenario: unknown record is an error") {
    auto r = parseScenario("scenario 1\nstation x\nfoo 1 2\n");
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().message.find("line 3") != std::string::npos);
}

TEST_CASE("scenario: 'v' before 'consist' is an error") {
    auto r = parseScenario("scenario 1\nstation x\nv sm42\n");
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().message.find("line 3") != std::string::npos);
}

TEST_CASE("scenario: bad direction is an error") {
    CHECK_FALSE(parseScenario("scenario 1\nstation x\nconsist 0 1 0\nv a\n").ok());
    CHECK_FALSE(parseScenario("scenario 1\nstation x\nconsist 0 1 2\nv a\n").ok());
    CHECK_FALSE(parseScenario("scenario 1\nstation x\nconsist 0 1 1 fast\nv a\n").ok());
}

TEST_CASE("scenario: missing or wrong version is an error") {
    CHECK_FALSE(parseScenario("station x\nconsist 0 1 1\nv a\n").ok());
    CHECK_FALSE(parseScenario("").ok());
    CHECK_FALSE(parseScenario("scenario 2\nstation x\n").ok());
    CHECK_FALSE(parseScenario("scenario 1\nconsist 0 1 1\nv a\n").ok());
    CHECK_FALSE(parseScenario("scenario 1\nstation x\nconsist 0 1 1\n").ok());
}

TEST_CASE("scenario: vehicle paintings round-trip") {
    auto r = parseScenario("scenario 1\nstation x\nconsist 0 1 1\nv sm42@6d-099 eaos\n");
    REQUIRE(r.ok());
    const auto& c = r.value().consists[0];
    REQUIRE(c.vehicles.size() == 2);
    CHECK(c.vehicles[0] == "sm42");
    CHECK(c.skins[0] == "6d-099");
    CHECK(c.skins[1].empty());
    auto back = parseScenario(formatScenario(r.value()));
    REQUIRE(back.ok());
    CHECK(back.value().consists[0].skins[0] == "6d-099");
    CHECK_FALSE(parseScenario("scenario 1\nstation x\nconsist 0 1 1\nv @x\n").ok());
}
