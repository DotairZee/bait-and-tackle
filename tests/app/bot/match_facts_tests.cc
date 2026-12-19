// SPDX-License-Identifier: GPL-3.0-or-later
// What the bot reads of the test match as its first turn starts.
#include <bot_match.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/ids/weapon.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace wh::bot;

TEST_CASE("the first turn is a worm's of a team, with the round going on", "[facts]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    CHECK((match.turn.team == 1 || match.turn.team == 2));
    CHECK(match.turn.worm >= 1);
    CHECK(playing_team(state) == match.turn.team);
    CHECK_FALSE(replay_due(state));
    CHECK_FALSE(round_over(state));
    CHECK(state_of(state, match.turn.team, match.turn.worm) == WormState::IDLE);
}

TEST_CASE("each team has its worms' health, and the other team's living worms are its enemies", "[facts]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const std::vector<std::int32_t> health = healths(state);
    REQUIRE(health.size() == 2);
    CHECK(health[0] == 2 * health_of(state, 1, 1));
    CHECK(health[1] == health[0]);
    CHECK(enemies(state, 1).size() == 2);
    CHECK(enemies(state, 2).size() == 2);

    const wh::sim::Worm* const worm = worm_of(state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    CHECK(worm_of(state, match.turn.team, 8) == nullptr);
    const Place here = place_of(*worm);
    CHECK(nearest(here, enemies(state, match.turn.team)) > 0);
    CHECK(nearest(here, {}) == 100'000);
}

TEST_CASE("distance is a straight line's, rounded down", "[facts]") {
    CHECK(distance({.x = 0, .y = 0}, {.x = 3, .y = 4}) == 5);
    CHECK(distance({.x = 10, .y = 10}, {.x = 10, .y = 10}) == 0);
    const std::array places{Place{.x = 100, .y = 0}, Place{.x = 7, .y = 0}};
    CHECK(nearest({.x = 0, .y = 0}, places) == 7);
}

TEST_CASE("the start has no crate, the scheme's mines lie on the map, and a team can choose its Bazooka", "[facts]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    CHECK(crates(state).empty());
    CHECK(crates(state, Weapon::BAZOOKA).empty());
    CHECK(crate_ids(state).empty());
    // Intermediate lays mines on the map.
    CHECK_FALSE(mines(state).empty());
    CHECK(weapon_of(state, 3) == Weapon::NONE);
    CHECK(can_choose(state, match.turn.team, Weapon::BAZOOKA));
    // The Intermediate scheme gives no Nuke, and the panel's own items are
    // chosen only while the teams have one.
    CHECK_FALSE(can_choose(state, match.turn.team, Weapon::NUCLEAR_BOMB));
    const std::size_t bazooka = wh::ids::weapon_index(Weapon::BAZOOKA);
    CHECK(ammo_of(state, Weapon::BAZOOKA) == std::max(state.data.teams.inventories[0].counts[bazooka], 0) +
                                                 std::max(state.data.teams.inventories[1].counts[bazooka], 0));
    CHECK(can_choose(state, match.turn.team, Weapon::DAMAGEX2) == (ammo_of(state, Weapon::DAMAGEX2) != 0));
}

TEST_CASE("a Bait & Tackle match's own weapons are counted, keyed and chosen as WA's are", "[facts][bt weapons]") {
    const testing::BotMatch match({.bt = {.on = true}});
    const wh::sim::MatchState& state = match.live->state();
    CHECK(hotkey_group(state, Weapon::BUFFALO_OF_LIES) == 11);
    CHECK(hotkey_group(state, Weapon::STICKY_GRENADE) == hotkey_group(state, Weapon::GRENADE));
    // Each alliance starts with a few of each.
    CHECK(ammo_of(state, Weapon::STICKY_GRENADE) > 0);
    CHECK(can_choose(state, match.turn.team, Weapon::STICKY_GRENADE));
    CHECK(can_choose(state, match.turn.team, Weapon::BOOMERANG));

    // A WA match has none of them.
    const testing::BotMatch wa;
    CHECK(ammo_of(wa.live->state(), Weapon::STICKY_GRENADE) == 0);
    CHECK_FALSE(can_choose(wa.live->state(), wa.turn.team, Weapon::STICKY_GRENADE));
}
