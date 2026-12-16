// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's walks: a path of points and moves, followed a step a
// frame, with the worm put at a fall's start and at the walk's end.
#include <computer/states.hh>
#include <teams/team_records.hh>

#include <wh/sim/state/worm_state.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>

using namespace wh::sim;
using wh::math::Fixed;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t START = 100;
constexpr std::int32_t WALK = 102;
constexpr std::int32_t CHARGE = 105;
constexpr std::int32_t PLAN = 123;

struct Record {
    std::int16_t x;
    std::int16_t y;
    std::int8_t move;
};

// Writes the records into the path from byte `at`, as the search lays
// them out: two little-endian 16-bit pixels and the move.
void lay_path(ComputerBlock& block, std::size_t at, std::initializer_list<Record> records) {
    for (const Record& record : records) {
        const auto x = static_cast<std::uint16_t>(record.x);
        const auto y = static_cast<std::uint16_t>(record.y);
        block.path.at(at) = static_cast<std::uint8_t>(x & 0xFFU);
        block.path.at(at + 1) = static_cast<std::uint8_t>(x >> 8U);
        block.path.at(at + 2) = static_cast<std::uint8_t>(y & 0xFFU);
        block.path.at(at + 3) = static_cast<std::uint8_t>(y >> 8U);
        block.path.at(at + 4) = static_cast<std::uint8_t>(record.move);
        at += 5;
    }
}

// A world whose team's worm 1 stands idle at pixel (x, y), taking its turn.
struct Walker {
    TestWorld world;
    EntityBlock& worm;
    ComputerBlock block{};

    Walker(std::int32_t x, std::int32_t y) : worm(world.place_worm(1, 1, x, y)) {
        team_record(world.state, 1).active_worm = 1;
        worm.state = static_cast<std::int32_t>(WormState::IDLE);
        block.team = 1;
    }

    void at(std::int32_t x, std::int32_t y) {
        worm.x = Fixed::from_int(x);
        worm.y = Fixed::from_int(y);
    }

    void frame() { follow_walk(block, world.state); }
};

}  // namespace

TEST_CASE("a walk to a spot with an empty path goes straight to the state after it", "[computer]") {
    ComputerBlock block{};
    block.state_counter = 4;
    block.unknown_2 = 9;
    lay_path(block, 16, {{7, 8, 0}});
    CHECK_FALSE(begin_walk(block, ComputerSpot{.x = 7, .y = 8, .walk = 16}, ComputerState::CHARGE));
    CHECK(block.state == CHARGE);
    CHECK(block.unknown_2 == 0);
    CHECK(block.state_counter == 0);
    CHECK(block.wait_frames == 10);

    block.unknown_2 = 9;
    CHECK_FALSE(begin_walk(block, ComputerSpot{.x = 7, .y = 8, .walk = 16}, ComputerState::PLAN));
    CHECK(block.state == PLAN);
    CHECK(block.unknown_2 == 9);
}

TEST_CASE("a walk starts at its spot's path, and the worm walks each step until it is there", "[computer]") {
    Walker walker(10, 30);
    ComputerBlock& block = walker.block;
    block.step_action = 3;
    block.step_frames = 7;
    lay_path(block, 5, {{10, 30, 1}, {14, 30, -1}, {4, 30, 0}});
    CHECK(begin_walk(block, ComputerSpot{.x = -2, .y = 30, .walk = 5}, ComputerState::CHARGE));
    CHECK(block.state == WALK);
    CHECK(block.next_state == CHARGE);
    CHECK(block.walk_start == (0xFFFE | (30 << 16)));
    CHECK(block.walk_start_index == 5);
    CHECK(block.walk_cursor == 5);
    CHECK(block.step_action == 0);
    CHECK(block.step_frames == 0);
    CHECK(block.step_to_x == -2);
    CHECK(block.step_to_y == 30);

    // Right, to pixel 14: the worm stands, so the step's time runs on.
    walker.frame();
    CHECK(block.step_action == 1);
    CHECK(block.step_from_x == 10);
    CHECK(block.walk_cursor == 10);
    CHECK(block.step_to_x == 14);
    CHECK(block.command == 1);
    CHECK(block.step_frames == 1);

    // Walking, it does not.
    block.command = 0;
    walker.worm.state = static_cast<std::int32_t>(WormState::WALKING);
    walker.at(10, 31);
    walker.frame();
    CHECK(block.command == 1);
    CHECK(block.step_frames == 1);

    // Three pixels short counts as there; the next step, left, starts at once.
    block.command = 0;
    walker.at(11, 31);
    walker.frame();
    CHECK(block.step_action == -1);
    CHECK(block.step_to_x == 4);
    CHECK(block.command == -1);
    CHECK(block.step_frames == 0);
    CHECK(block.state == WALK);

    // There, the walk ends in the same frame: the worm is put at the last
    // point, and the charge follows.
    block.failures = 3;
    block.unknown_2 = 9;
    walker.at(6, 30);
    walker.frame();
    CHECK(walker.worm.x == Fixed::from_int(4));
    CHECK(block.state == CHARGE);
    CHECK(block.failures == 0);
    CHECK(block.unknown_2 == 0);
    CHECK(block.wait_frames == 10);
}

TEST_CASE("a walking worm that strays or takes too long fails the walk", "[computer]") {
    Walker walker(10, 30);
    ComputerBlock& block = walker.block;
    lay_path(block, 0, {{10, 30, -1}, {5, 30, 0}});
    CHECK(begin_walk(block, ComputerSpot{.x = 10, .y = 30, .walk = 0}, ComputerState::PLAN));

    // Too far off the step: a failure, and the planning starts again.
    walker.at(40, 30);
    walker.frame();
    CHECK(block.failures == 1);
    CHECK(block.state == START);

    // A worm that stands for more than 50 frames: one more.
    block.state = WALK;
    walker.at(9, 30);
    for (int frames = 0; frames < 49; ++frames) {
        walker.frame();
    }

    CHECK(block.state == WALK);
    CHECK(block.step_frames == 50);
    walker.frame();
    CHECK(block.failures == 2);
    CHECK(block.state == START);

    // Both in one frame count twice.
    block.state = WALK;
    walker.at(40, 30);
    walker.frame();
    CHECK(block.failures == 4);

    // Left, four pixels short: not there yet.
    block.state = WALK;
    block.step_frames = 0;
    block.command = 0;
    walker.at(9, 30);
    walker.frame();
    CHECK(block.command == -1);
    CHECK(block.step_action == -1);
}

TEST_CASE("a worm that cannot act holds the walk", "[computer]") {
    Walker walker(10, 30);
    ComputerBlock& block = walker.block;
    lay_path(block, 0, {{10, 30, 1}, {20, 30, 0}});
    CHECK(begin_walk(block, ComputerSpot{.x = 10, .y = 30, .walk = 0}, ComputerState::PLAN));
    walker.worm.state = static_cast<std::int32_t>(WormState::CHARGING);
    walker.frame();
    CHECK(block.step_action == 0);
    CHECK(block.command == 0);
}

TEST_CASE("a jump's keys go once, and the worm must land at the step's end", "[computer]") {
    for (const std::int8_t move : {std::int8_t{-3}, std::int8_t{-2}, std::int8_t{2}, std::int8_t{3}}) {
        Walker walker(10, 30);
        ComputerBlock& block = walker.block;
        lay_path(block, 0, {{10, 30, move}, {20, 25, 0}});
        CHECK(begin_walk(block, ComputerSpot{.x = 10, .y = 30, .walk = 0}, ComputerState::PLAN));
        walker.frame();
        CHECK(block.command == move);
        CHECK(block.step_sent == 1);

        block.command = 0;
        walker.at(17, 25);
        walker.frame();
        CHECK(block.command == 0);
        CHECK(block.state == PLAN);
        CHECK(walker.worm.x == Fixed::from_int(20));
    }

    Walker walker(10, 30);
    ComputerBlock& block = walker.block;
    lay_path(block, 0, {{10, 30, 2}, {20, 25, 0}});
    CHECK(begin_walk(block, ComputerSpot{.x = 10, .y = 30, .walk = 0}, ComputerState::PLAN));
    walker.frame();
    walker.at(14, 25);
    walker.frame();
    CHECK(block.failures == 1);
    CHECK(block.state == START);
    CHECK(block.step_action == 2);
}

TEST_CASE("a fall puts the worm at its start; a worm that fits nowhere fails", "[computer]") {
    Walker walker(5, 5);
    ComputerBlock& block = walker.block;
    lay_path(block, 0, {{10, 30, 4}, {10, 40, 0}});
    CHECK(begin_walk(block, ComputerSpot{.x = 10, .y = 30, .walk = 0}, ComputerState::PLAN));
    walker.frame();
    CHECK(walker.worm.x == Fixed::from_int(10));
    CHECK(walker.worm.y == Fixed::from_int(30));
    CHECK(block.step_action == 0);
    CHECK(block.step_frames == 1);
    walker.frame();
    CHECK(walker.worm.y == Fixed::from_int(40));
    CHECK(block.state == PLAN);

    // The fall's start is land.
    walker.world.solid(10, 30, 11, 31);
    walker.at(5, 5);
    block.failures = 0;
    CHECK(begin_walk(block, ComputerSpot{.x = 10, .y = 30, .walk = 0}, ComputerState::PLAN));
    walker.frame();
    CHECK(walker.worm.x == Fixed::from_int(5));
    CHECK(block.step_action == 0);
    CHECK(block.failures == 1);
    CHECK(block.state == START);

    // So is the walk's end.
    lay_path(block, 20, {{5, 5, 0}, {10, 30, 0}});
    block.state = WALK;
    block.walk_cursor = 20;
    block.step_to_x = 10;
    block.step_to_y = 30;
    walker.frame();
    CHECK(block.failures == 2);
    CHECK(block.state == START);
}

TEST_CASE("a fall that has taken more than 50 frames fails; a move it does not know waits", "[computer]") {
    Walker walker(10, 30);
    ComputerBlock& block = walker.block;
    block.state = WALK;
    block.step_action = 4;
    block.step_frames = 50;
    block.step_to_x = 10;
    block.step_to_y = 40;
    walker.frame();
    CHECK(block.failures == 1);
    CHECK(block.state == START);
    CHECK(block.step_action == 4);

    // A worm at the fall's end ends the step, and the walk ends with it.
    walker.at(10, 40);
    lay_path(block, 0, {{10, 40, 0}});
    block.walk_cursor = 0;
    block.state = WALK;
    block.next_state = PLAN;
    block.step_action = 4;
    block.step_frames = 3;
    walker.frame();
    CHECK(block.state == PLAN);
    CHECK(block.failures == 0);

    block.state = WALK;
    block.step_action = 7;
    walker.frame();
    CHECK(block.step_action == 7);
    CHECK(block.state == WALK);
    CHECK(block.command == 0);
}
