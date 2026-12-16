#include "te/sim/command_queue.hpp"

#include <doctest/doctest.h>

#include <vector>

namespace {
struct TestCommand {
    int value = 0;
};
} // namespace

TEST_CASE("CommandQueue: applies due commands in push order, keeps future ones") {
    te::sim::CommandQueue<TestCommand> q;
    q.push(5, 0, {1});
    q.push(3, 1, {2});
    q.push(7, 0, {3});
    q.push(5, 2, {4});

    std::vector<int> seen;
    q.consume(5, [&](const auto& e) { seen.push_back(e.command.value); });
    CHECK(seen == std::vector<int>{1, 2, 4}); // tick 3 was late -> applied now
    CHECK(q.size() == 1);

    seen.clear();
    q.consume(6, [&](const auto& e) { seen.push_back(e.command.value); });
    CHECK(seen.empty());
    q.consume(7, [&](const auto& e) { seen.push_back(e.command.value); });
    CHECK(seen == std::vector<int>{3});
    CHECK(q.empty());
}
