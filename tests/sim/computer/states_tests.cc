// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's states that finish their work in a frame: starting the
// planning, waiting for its worm, the worm select key, giving up, the
// target, and the shot: its stray, its aim and its charge.
#include <computer/states.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>

#include <wh/sim/state/worm_state.hh>

#include <support/test_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <utility>

using namespace wh::sim;
using wh::sim::testing::TestMatch;

namespace {

constexpr std::int32_t START = 100;
constexpr std::int32_t DONE = 101;
constexpr std::int32_t AIM = 104;
constexpr std::int32_t CHARGE = 105;
constexpr std::int32_t SHOT = 106;
constexpr std::int32_t WAIT_STILL = 107;
constexpr std::int32_t PLAN = 123;
constexpr std::int32_t GIVE_UP = 126;

constexpr std::size_t HELD = 15;

std::int32_t state(WormState worm_state) { return static_cast<std::int32_t>(worm_state); }

// A block in state `at`, its ten frames' wait over.
ComputerBlock block_in(std::int32_t at) {
    ComputerBlock block{};
    block.team = 1;
    block.state = at;
    block.state_counter = 3;
    return block;
}

// The computer's own generator's next draw, as it strays a shot.
std::int32_t next_draw(std::uint32_t& random) {
    random = random * 0x19660DU + 0x3C6EF35FU;
    return static_cast<std::int32_t>((random >> 8) & 0xFFFFU) - 0x8000;
}

}  // namespace

TEST_CASE("the planning starts again, unless walks failed more than five times this turn", "[computer]") {
    ComputerBlock block = block_in(START);
    block.failures = 5;
    block.plan[PLAN_KIND] = 3;
    block.route_worm = 2;
    block.planning_worm = 2;
    start_planning(block);
    CHECK(block.state == PLAN);
    CHECK(block.plan[PLAN_KIND] == 0);
    CHECK(block.route_worm == 0);
    CHECK(block.planning_worm == 0);
    CHECK(block.state_counter == 0);
    CHECK(block.wait_frames == 10);

    block = block_in(START);
    block.failures = 6;
    block.plan[PLAN_KIND] = 3;
    start_planning(block);
    CHECK(block.state == GIVE_UP);
    CHECK(block.plan[PLAN_KIND] == 3);
    CHECK(block.state_counter == 0);
    CHECK(block.wait_frames == 10);
}

TEST_CASE("the computer waits for its worm to stand idle, then goes to the state it waited for", "[computer]") {
    for (const auto& [worm_state, goes] : {std::pair{WormState::IDLE, true}, std::pair{WormState::IDLE_BLOCKED, true},
                                           std::pair{WormState::WALKING, false}}) {
        ComputerBlock block = block_in(WAIT_STILL);
        block.command = 5;
        block.next_state = CHARGE;
        block.unknown_2 = 9;
        block.worm_answer[2] = state(worm_state);
        wait_still(block);
        CHECK(block.command == 0);
        CHECK(block.state == (goes ? CHARGE : WAIT_STILL));
        CHECK(block.unknown_2 == (goes ? 0 : 9));
    }

    // Only a wait for the charge clears that word.
    ComputerBlock block = block_in(WAIT_STILL);
    block.next_state = START;
    block.unknown_2 = 9;
    block.worm_answer[2] = state(WormState::IDLE);
    wait_still(block);
    CHECK(block.state == START);
    CHECK(block.unknown_2 == 9);
    CHECK(block.wait_frames == 10);
}

TEST_CASE("the worm select key, giving up and the target each press their keys and move on", "[computer]") {
    ComputerBlock block = block_in(124);
    block.next_state = CHARGE;
    block.unknown_2 = 9;
    press_next_worm(block);
    CHECK(block.command == 111);
    CHECK(block.state == CHARGE);
    CHECK(block.unknown_2 == 0);
    CHECK(block.wait_frames == 10);

    block = block_in(124);
    block.next_state = PLAN;
    block.unknown_2 = 9;
    press_next_worm(block);
    CHECK(block.state == PLAN);
    CHECK(block.unknown_2 == 9);

    block = block_in(GIVE_UP);
    give_up(block);
    CHECK(block.command == 100);
    CHECK(block.state == DONE);
    CHECK(block.state_counter == 0);

    block = block_in(117);
    choose_target(block);
    CHECK(block.command == 110);
    CHECK(block.state == 118);
    CHECK(block.wait_frames == 10);
}

TEST_CASE("a skilled computer's shot keeps its aim and power, rounded to their steps", "[computer]") {
    TestMatch match({1});
    ComputerBlock block = block_in(103);
    block.skill = 100;
    block.random = 1234;
    block.plan[PLAN_WEAPON] = static_cast<std::int32_t>(HELD);
    block.plan[PLAN_ANGLE] = 0x4123;
    block.plan[PLAN_POWER] = 0x8000;
    prepare_shot(block, match.state);
    CHECK(block.plan[PLAN_ANGLE] == 0x4000);
    CHECK(block.plan[PLAN_POWER] == 37 * 0x369);
    // Two draws, made all the same.
    std::uint32_t random = 1234;
    static_cast<void>(next_draw(random));
    static_cast<void>(next_draw(random));
    CHECK(block.random == random);
    // The weapon has no fuse and is not in hand: it is chosen.
    CHECK(block.command == 108);
    CHECK(block.state == AIM);
    CHECK(block.wait_frames == 10);
}

TEST_CASE("an unskilled computer's shot strays by its draws, inside the aim's and the power's range", "[computer]") {
    TestMatch match({1});

    for (const std::uint32_t seed : {1U, 77U, 0xDEADBEEFU, 0x80000000U}) {
        for (const std::int32_t skill : {0, 37}) {
            ComputerBlock block = block_in(103);
            block.skill = skill;
            block.random = seed;
            block.plan[PLAN_WEAPON] = static_cast<std::int32_t>(HELD);
            block.plan[PLAN_ANGLE] = 0x200;
            block.plan[PLAN_POWER] = 0xFF00;
            prepare_shot(block, match.state);

            std::uint32_t random = seed;
            std::int32_t angle = 0x200 + next_draw(random) * (100 - skill) / 800;
            angle = angle < 0 ? 0 : (angle > 0x10000 ? 0x10000 : angle / 0x200 * 0x200);
            std::int32_t power = 0xFF00 + next_draw(random) * (100 - skill) / 800;
            power = power < 0x1999 ? 0x1999 : (power > 0x10000 ? 0x10000 : power);
            CAPTURE(seed, skill);
            CHECK(block.plan[PLAN_ANGLE] == angle);
            CHECK(block.plan[PLAN_POWER] == power / 0x369 * 0x369);
        }
    }
}

TEST_CASE("a weapon with a fuse has it set in whole seconds, 1 to 5; a weapon in hand is not chosen again",
          "[computer]") {
    TestMatch match({1});
    WeaponDef& weapon = match.state.setup.weapons[HELD];
    weapon.aim_style = AimStyle::AIMED;
    weapon.options = std::to_underlying(FiringMode::CHARGED);

    struct Case {
        std::int32_t frames;
        std::int32_t seconds;
    };

    for (const Case test : {Case{-100, 1}, Case{24, 1}, Case{125, 3}, Case{124, 2}, Case{1000, 5}}) {
        ComputerBlock block = block_in(103);
        block.skill = 100;
        block.plan[PLAN_WEAPON] = static_cast<std::int32_t>(HELD);
        block.plan[PLAN_FUSE_FRAMES] = test.frames;
        prepare_shot(block, match.state);
        CHECK(block.fuse_seconds == test.seconds);
        CHECK(block.command == 109);
    }

    // In hand: only the fuse; without a fuse, nothing.
    match.team(1).block.weapon = static_cast<wh::ids::Weapon>(HELD);
    ComputerBlock block = block_in(103);
    block.skill = 100;
    block.plan[PLAN_WEAPON] = static_cast<std::int32_t>(HELD);
    prepare_shot(block, match.state);
    CHECK(block.command == 107);

    weapon.options = 0;
    block = block_in(103);
    block.skill = 100;
    block.fuse_seconds = 4;
    block.plan[PLAN_WEAPON] = static_cast<std::int32_t>(HELD);
    prepare_shot(block, match.state);
    CHECK(block.command == 0);
    CHECK(block.fuse_seconds == 4);
}

TEST_CASE("the computer turns first, then aims a key a frame, then charges", "[computer]") {
    TestMatch match({1});
    team_record(match.state, 1).active_worm = 1;
    Worm& worm = match.worm(1, 1);
    worm.entity.block.state = state(WormState::AIMING);
    worm.block.aim_angle = 0x6000;
    ComputerBlock block = block_in(AIM);
    block.plan[PLAN_FACING] = -1;
    block.plan[PLAN_ANGLE] = 0x5000;
    aim(block, match.state);
    CHECK(block.command == 102);
    CHECK(block.plan[PLAN_FACING] == 0);

    block.plan[PLAN_FACING] = 1;
    aim(block, match.state);
    CHECK(block.command == 103);

    aim(block, match.state);
    CHECK(block.command == 113);
    block.plan[PLAN_ANGLE] = 0x7000;
    aim(block, match.state);
    CHECK(block.command == 112);

    block.command = 0;
    block.unknown_2 = 9;
    block.plan[PLAN_ANGLE] = 0x6000;
    aim(block, match.state);
    CHECK(block.command == 0);
    CHECK(block.state == CHARGE);
    CHECK(block.unknown_2 == 0);
    CHECK(block.wait_frames == 10);

    // A worm that cannot aim now is waited for.
    for (const WormState other : {WormState::IDLE, WormState::WALKING, WormState::STUCK, WormState::IDLE_BLOCKED}) {
        worm.entity.block.state = state(other);
        block = block_in(AIM);
        block.plan[PLAN_ANGLE] = 0x5000;
        aim(block, match.state);
        CHECK(block.command == 113);
    }

    worm.entity.block.state = state(WormState::CHARGING);
    block = block_in(AIM);
    block.plan[PLAN_FACING] = 1;
    aim(block, match.state);
    CHECK(block.command == 0);
    CHECK(block.state == AIM);
    CHECK(block.plan[PLAN_FACING] == 1);
}

TEST_CASE("the computer holds fire until the plan's power, and starts again if its worm stops aiming", "[computer]") {
    TestMatch match({1});
    team_record(match.state, 1).active_worm = 1;
    Worm& worm = match.worm(1, 1);
    ComputerBlock block = block_in(CHARGE);
    block.plan[PLAN_POWER] = 0x8000;

    worm.entity.block.state = state(WormState::AIMING);
    worm.block.weapon_power = wh::math::Fixed::from_raw(0x9000);
    charge(block, match.state);
    CHECK(block.command == 104);
    CHECK(block.state == CHARGE);

    block.command = 0;
    worm.entity.block.state = state(WormState::CHARGING);
    worm.block.weapon_power = wh::math::Fixed::from_raw(0x7FFF);
    charge(block, match.state);
    CHECK(block.command == 0);
    CHECK(block.state == CHARGE);

    worm.block.weapon_power = wh::math::Fixed::from_raw(0x8000);
    charge(block, match.state);
    CHECK(block.command == 105);
    CHECK(block.state == SHOT);
    CHECK(block.wait_frames == 10);

    // A worm neither aiming nor charging: the planning starts again, but a
    // power already reached fires all the same.
    worm.entity.block.state = state(WormState::IDLE);
    worm.block.weapon_power = wh::math::Fixed::from_raw(0);
    block = block_in(CHARGE);
    block.plan[PLAN_POWER] = 0x8000;
    charge(block, match.state);
    CHECK(block.command == 0);
    CHECK(block.state == START);

    worm.block.weapon_power = wh::math::Fixed::from_raw(0x8000);
    block = block_in(CHARGE);
    block.plan[PLAN_POWER] = 0x8000;
    charge(block, match.state);
    CHECK(block.command == 105);
    CHECK(block.state == SHOT);
}
