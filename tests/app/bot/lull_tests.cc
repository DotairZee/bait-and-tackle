// SPDX-License-Identifier: GPL-3.0-or-later
// A team's turns that got nowhere, counted on the test match with its land
// gone or everywhere, as the turns are said to go from team to team.
#include <bot_match.hh>

#include <wh/bot/judge.hh>
#include <wh/bot/lull.hh>
#include <wh/bot/match_facts.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>

using namespace wh::bot;

namespace {

constexpr Turn ONE{.team = 1, .worm = 1};
constexpr Turn TWO{.team = 2, .worm = 1};

// The test match with `land` for every byte of its land.
std::unique_ptr<wh::sim::MatchState> with_land(const testing::BotMatch& match, std::uint8_t land) {
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    std::ranges::fill(state->landscape.mask.rows, land);
    return state;
}

std::int32_t& health(wh::sim::MatchState& state, Turn worm) {
    return state.data.teams.teams.at(worm.team - 1).worms.at(worm.worm - 1).health;
}

}  // namespace

TEST_CASE("a team's own turns in a row that hurt next to nobody are its lull, and a good attack ends it", "[lull]") {
    const testing::BotMatch match;
    const auto state = with_land(match, 0);
    Lulls lulls;
    CHECK(lulls.of(1).turns == 0);
    lulls.note(*state, ONE);
    CHECK(lulls.of(1).turns == 0);
    lulls.note(*state, TWO);
    CHECK(lulls.of(1).turns == 1);
    CHECK(lulls.of(2).turns == 0);

    // A scratch is next to nobody hurt, and what a team did to itself is
    // nothing done to the enemy.
    health(*state, ONE) -= REASONABLE_DAMAGE - 1;
    health(*state, TWO) -= REASONABLE_DAMAGE;
    lulls.note(*state, ONE);
    CHECK(lulls.of(2).turns == 1);
    lulls.note(*state, TWO);
    CHECK(lulls.of(1).turns == 2);

    health(*state, ONE) -= REASONABLE_DAMAGE;
    lulls.note(*state, ONE);
    CHECK(lulls.of(2).turns == 0);
    CHECK(lulls.of(1).turns == 2);
    CHECK(lulls.of(0).turns == 0);
    CHECK(lulls.of(MOST_WORMS).turns == 0);
}

TEST_CASE("a lull remembers the last places its worms ended a turn at with no shot, and none with one", "[lull]") {
    const testing::BotMatch match;
    const auto open = with_land(match, 0);
    const auto shut = with_land(match, 0xFF);
    const wh::sim::Worm* const worm = worm_of(*shut, ONE.team, ONE.worm);
    REQUIRE(worm != nullptr);
    Lulls lulls;
    lulls.note(*open, ONE);
    lulls.note(*open, TWO);
    CHECK(lulls.of(1).stood.empty());
    for (std::size_t turn = 0; turn < 2 * MOST_STOOD; ++turn) {
        lulls.note(*shut, ONE);
        lulls.note(*shut, TWO);
        REQUIRE(lulls.of(1).stood.size() == std::min(turn + 1, MOST_STOOD));
        CHECK(lulls.of(1).stood.back().x == place_of(*worm).x);
        CHECK(lulls.of(1).stood.back().y == place_of(*worm).y);
    }

    // A dead worm stands nowhere.
    Lulls others;
    health(*shut, ONE) = 0;
    others.note(*shut, ONE);
    others.note(*shut, TWO);
    CHECK(others.of(1).turns == 1);
    CHECK(others.of(1).stood.empty());
}
