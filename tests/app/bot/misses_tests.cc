// SPDX-License-Identifier: GPL-3.0-or-later
// Hands that miss: how far off a plan's aims, powers and points go.
#include <wh/bot/judge.hh>
#include <wh/bot/misses.hh>
#include <wh/bot/plan.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <cstdlib>

namespace wh::bot {

namespace {

constexpr std::int32_t POWER = 20;
constexpr std::int32_t POINT_X = 700;

Plan shot() {
    return {.steps = {hold(Key::RIGHT, 40), select(Weapon::BAZOOKA), aim(AIM_LEVEL), hold(Key::SPACE, POWER)},
            .words = "shot"};
}

// How far off `difficulty`'s aims go on the whole, over many draws.
std::int64_t aims_off(Difficulty difficulty) {
    constexpr std::uint32_t DRAWS = 400;
    std::int64_t off = 0;
    for (std::uint32_t draw = 1; draw <= DRAWS; ++draw) {
        off += std::abs(missed(shot(), spread_of(difficulty), draw).steps[2].a - AIM_LEVEL);
    }

    return off / DRAWS;
}

}  // namespace

TEST_CASE("the easier the level the farther its hands go off, and Expert's never do", "[misses]") {
    CHECK(aims_off(Difficulty::EXPERT) == 0);
    CHECK(aims_off(Difficulty::HARD) > 0);
    CHECK(aims_off(Difficulty::MEDIUM) > aims_off(Difficulty::HARD));
    CHECK(aims_off(Difficulty::EASY) > aims_off(Difficulty::MEDIUM));
}

TEST_CASE("a miss changes a shot's aim, power and point, either way, and nothing else", "[misses]") {
    const Spread spread{.aim = 4 * AIM_STEP, .power = 400, .point = 4000};
    std::array<bool, 2> ways{};
    for (std::uint32_t draw = 1; draw <= 40; ++draw) {
        const Plan off = missed(shot(), spread, draw);
        REQUIRE(off.steps.size() == shot().steps.size());
        CHECK(off.steps[0].a == shot().steps[0].a);
        CHECK(off.steps[1].weapon == Weapon::BAZOOKA);
        CHECK(off.steps[3].a >= 1);
        ways.at(off.steps[3].a > POWER ? 1 : 0) = true;
        // The same draw misses the same.
        CHECK(missed(shot(), spread, draw).steps[2].a == off.steps[2].a);
    }

    CHECK(ways == std::array{true, true});
    const Plan strike{.steps = {select(Weapon::AIR_STRIKE), point({.x = POINT_X, .y = 100}), click()},
                      .words = "strike"};
    CHECK(missed(strike, spread, 1).steps[1].a != POINT_X);
}

TEST_CASE("a watched walker is set off late by hands that miss, never early", "[misses]") {
    const Plan sheep{.steps = {select(Weapon::SHEEP), tap(Key::SPACE), watch(300)}, .words = "sheep"};
    std::int32_t late = 0;
    for (std::uint32_t draw = 1; draw <= 40; ++draw) {
        const Step step = missed(sheep, spread_of(Difficulty::MEDIUM), draw).steps[2];
        CHECK(step.a == 300);
        CHECK(step.b >= 0);
        late += step.b;
        CHECK(missed(sheep, spread_of(Difficulty::EXPERT), draw).steps[2].b == 0);
    }

    CHECK(late > 0);
}

TEST_CASE("the rope's throws and a teleport's place stay as they were planned", "[misses]") {
    const Spread spread{.aim = 4 * AIM_STEP, .power = 400, .point = 4000};
    const Plan roped{.steps = {select(Weapon::NINJA_ROPE), aim(AIM_LEVEL), hold(Key::SPACE, POWER),
                               select(Weapon::TELEPORT), point({.x = POINT_X, .y = 100}), click()},
                     .words = "rope"};
    const Plan off = missed(roped, spread, 7);
    CHECK(off.steps[1].a == AIM_LEVEL);
    CHECK(off.steps[2].a == POWER);
    CHECK(off.steps[4].a == POINT_X);
}

}  // namespace wh::bot
