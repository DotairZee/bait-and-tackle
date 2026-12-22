// SPDX-License-Identifier: GPL-3.0-or-later
// A drill's plan judged by the match it left: nothing done is worth nothing
// but the distances its use counts.
#include <bot_match.hh>

#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace wh::bot;

TEST_CASE("the match as it was is worth nothing for an item that hurts", "[judge]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const Use use = GENERATE(Use::CHARGED, Use::HOMING, Use::SHOT, Use::PLACED, Use::FLIER, Use::TARGETED,
                             Use::IN_PLACE, Use::DOUBLED, Use::GIRDER, Use::FROM_CRATE);
    const Before before = before_of(state, Weapon::BAZOOKA);
    CHECK(before.health == healths(state));
    CHECK(judge(Weapon::BAZOOKA, use, before, state, match.turn) == 0);
}

TEST_CASE("an item that moves the worm counts how far it ends from the nearest enemy worm", "[judge]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const Use use = GENERATE(Use::TELEPORT, Use::ROPE, Use::BLOWTORCH, Use::JET_PACK, Use::BUNGEE, Use::PARACHUTE);
    const wh::sim::Worm* const worm = worm_of(state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const std::int64_t away = nearest(place_of(*worm), enemies(state, match.turn.team));
    CHECK(judge(Weapon::TELEPORT, use, before_of(state, Weapon::TELEPORT), state, match.turn) == -away);
}

TEST_CASE("a mine laid by no plan counts as one that went off", "[judge]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    CHECK(judge(Weapon::MINE, Use::MINE, before_of(state, Weapon::MINE), state, match.turn) == -1000);
}

TEST_CASE("health lost counts ten a point for the other team and twenty against for the turn's own", "[judge]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    Before before = before_of(state, Weapon::BAZOOKA);
    // As if each team had had ten more points before.
    for (std::int32_t& health : before.health) {
        health += 10;
    }

    CHECK(judge(Weapon::BAZOOKA, Use::CHARGED, before, state, match.turn) == (10 * 10) - (20 * 10));
}

TEST_CASE("an attack is reasonable once the enemy lost ten health in all, and more than the team's own", "[judge]") {
    const Turn turn{.team = 1, .worm = 1};
    const std::vector<std::size_t> sides{0, 1, 2};
    const std::vector<std::int32_t> before{400, 400, 400};
    CHECK(reasonable_attack(before, std::vector<std::int32_t>{400, 395, 395}, sides, turn));
    CHECK(reasonable_attack(before, std::vector<std::int32_t>{380, 370, 400}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, std::vector<std::int32_t>{400, 391, 400}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, std::vector<std::int32_t>{370, 370, 400}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, before, sides, turn));
}

TEST_CASE("an attack that costs the team its last worm is reasonable only when no enemy worm outlives it", "[judge]") {
    const Turn turn{.team = 1, .worm = 1};
    const std::vector<std::size_t> sides{0, 1, 2};
    const std::vector<std::int32_t> before{9, 58, 0};
    CHECK(reasonable_attack(before, std::vector<std::int32_t>{1, 28, 0}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, std::vector<std::int32_t>{0, 28, 0}, sides, turn));
    CHECK(reasonable_attack(before, std::vector<std::int32_t>{0, 0, 0}, sides, turn));
}

TEST_CASE("a near miss orders the attacks tuned: a point less for each five pixels away, none past", "[judge]") {
    CHECK(near_miss_value(0) == NEAR_MISS_VALUE);
    CHECK(near_miss_value(-3) == NEAR_MISS_VALUE);
    CHECK(near_miss_value(NEAR_MISS_PIXELS * 10) == NEAR_MISS_VALUE - 10);
    CHECK(near_miss_value(NEAR_MISS_PIXELS * 100) == 0);
    CHECK(near_miss_value(100'000) == 0);
}
