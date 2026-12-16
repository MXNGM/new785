#include "te/core/arena.hpp"
#include "te/core/clock.hpp"
#include "te/core/handle.hpp"

#include <doctest/doctest.h>

#include <string>

TEST_CASE("Handle: null, create, stale detection") {
    struct Tag {};
    te::HandlePool<std::string, Tag> pool;
    te::Handle<Tag> null;
    CHECK(null.isNull());
    CHECK(pool.get(null) == nullptr);

    auto a = pool.create("a");
    auto b = pool.create("b");
    CHECK_FALSE(a.isNull());
    CHECK(*pool.get(a) == "a");
    CHECK(*pool.get(b) == "b");
    CHECK(pool.size() == 2);

    CHECK(pool.destroy(a));
    CHECK_FALSE(pool.destroy(a)); // double destroy
    CHECK(pool.get(a) == nullptr);

    auto c = pool.create("c"); // reuses a's slot with a new generation
    CHECK(c.index() == a.index());
    CHECK(c.generation() != a.generation());
    CHECK(pool.get(a) == nullptr);
    CHECK(*pool.get(c) == "c");
}

TEST_CASE("LinearArena: alignment, reset, high water mark") {
    te::LinearArena arena(256);
    auto bytes = arena.allocArray<char>(3);
    REQUIRE(bytes.size() == 3);
    auto doubles = arena.allocArray<double>(4);
    REQUIRE(doubles.size() == 4);
    CHECK(reinterpret_cast<std::uintptr_t>(doubles.data()) % alignof(double) == 0);
    CHECK(doubles[0] == 0.0);
    const auto used = arena.used();
    arena.reset();
    CHECK(arena.used() == 0);
    CHECK(arena.highWaterMark() == used);
}

TEST_CASE("FixedStepClock: tick counting and alpha") {
    te::FixedStepClock clock(60, 8);
    CHECK(clock.advance(1.0 / 60.0) == 1);
    CHECK(clock.advance(0.5 / 60.0) == 0);
    CHECK(clock.alpha() == doctest::Approx(0.5));
    CHECK(clock.advance(0.5 / 60.0) == 1);

    // One second at 60 FPS = exactly 60 ticks.
    te::FixedStepClock c2(60, 8);
    te::u32 total = 0;
    for (int i = 0; i < 60; ++i) total += c2.advance(1.0 / 60.0);
    CHECK(total == 60);

    // A 1 s hitch is clamped to maxTicksPerFrame, rest is dropped.
    te::FixedStepClock c3(60, 8);
    CHECK(c3.advance(1.0) == 8);
    CHECK(c3.droppedSeconds() == doctest::Approx(52.0 / 60.0));
}
