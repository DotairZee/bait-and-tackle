// SPDX-License-Identifier: GPL-3.0-or-later
// Four teams in two alliances: teams 1 and 3 against 2 and 4. What the bot
// counts for or against a turn goes by sides, so an ally's worm is no enemy.
#include <bot_match.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/choice.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/lull.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/player.hh>
#include <wh/bot/position.hh>
#include <wh/bot/rope_search.hh>
#include <wh/sim/state/bt_hazards.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <variant>
#include <vector>

using namespace wh::bot;

namespace {

constexpr std::int64_t TEST_BUDGET = 150'000;
constexpr std::uint32_t TEAMS = 4;
constexpr std::int32_t FAR_BELOW = 1000;

// The teams of the turn's side and the other's, as the match has them.
struct Allied {
    Allied() : match({.sides = {0, 1, 0, 1}}), state(std::make_unique<wh::sim::MatchState>(match.live->state())) {
        turn = match.turn;
        ally = ((turn.team + 1) % TEAMS) + 1;
        enemy = (turn.team % TEAMS) + 1;
        other_enemy = ((turn.team + 2) % TEAMS) + 1;
    }

    // No land left anywhere, and the water far below.
    void clear_land() const {
        std::ranges::fill(state->landscape.mask.rows, std::uint8_t{0});
        state->data.frame.water_level = state->landscape.mask.height + FAR_BELOW;
    }

    [[nodiscard]] std::int32_t& health(std::uint32_t team, std::uint32_t worm) const {
        return state->data.teams.teams.at(team - 1).worms.at(worm - 1).health;
    }

    // The worms of `team` have died.
    void bury(std::uint32_t team) const {
        for (wh::sim::WormRecord& worm : state->data.teams.teams.at(team - 1).worms) {
            worm.health = 0;
        }
    }

    [[nodiscard]] wh::sim::Worm& worm(std::uint32_t team, std::uint32_t slot) const {
        for (auto& node : state->objects) {
            if (auto* found = std::get_if<wh::sim::Worm>(&node.kind);
                found != nullptr && !node.removed && found->block.team == team && found->block.slot == slot) {
                return *found;
            }
        }

        throw std::out_of_range("no such worm");
    }

    // Puts a worm `away` pixels to the right of the turn's.
    void put(std::uint32_t team, std::uint32_t slot, std::int32_t away) const {
        const wh::sim::Worm& own = worm(turn.team, turn.worm);
        worm(team, slot).entity.block.x = wh::math::Fixed::from_int(place_of(own).x + away);
        worm(team, slot).entity.block.y = own.entity.block.y;
    }

    // A ledge above `at` for the rope to hold on to.
    void ledge_above(Place at) const {
        constexpr std::int32_t ABOVE = 120;
        constexpr std::int32_t HALF_WIDTH = 220;
        constexpr std::int32_t THICKNESS = 6;
        wh::sim::CollisionMask& mask = state->landscape.mask;
        for (std::int32_t y = std::max(at.y - ABOVE - THICKNESS, 0); y < at.y - ABOVE; ++y) {
            for (std::int32_t x = std::max(at.x - HALF_WIDTH, 0); x < std::min(at.x + HALF_WIDTH, mask.width); ++x) {
                std::uint8_t& bits =
                    mask.rows.at((static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / 8));
                bits = static_cast<std::uint8_t>(bits | (1U << (x % 8)));
            }
        }
    }

    [[nodiscard]] Moment moment() const {
        const Moment live = match.moment();
        return {.state = *state,
                .input = live.input,
                .devices = live.devices,
                .now_ms = live.now_ms,
                .timing = live.timing,
                .online = live.online};
    }

    testing::BotMatch match;
    std::unique_ptr<wh::sim::MatchState> state;
    Turn turn;
    std::uint32_t ally = 0;
    std::uint32_t enemy = 0;
    std::uint32_t other_enemy = 0;
};

// What a turn that took `lost` off the first worm of `team` is worth beside
// one that hurt nobody.
std::int64_t worth_of_hurting(const Allied& allied, std::uint32_t team, std::int32_t lost, const Taste& taste) {
    const Before before = before_of(*allied.state, Weapon::BAZOOKA);
    const std::int64_t nothing = judge_turn(Weapon::BAZOOKA, before, *allied.state, allied.turn, taste);
    std::int32_t& health = allied.health(team, 1);
    health -= lost;
    const std::int64_t hurt = judge_turn(Weapon::BAZOOKA, before, *allied.state, allied.turn, taste);
    health += lost;
    return hurt - nothing;
}

}  // namespace

TEST_CASE("a turn that hurts or kills an ally counts against it, at every difficulty and for every personality",
          "[alliance]") {
    const Allied allied;
    const Difficulty difficulty = GENERATE(Difficulty::MEDIUM, Difficulty::HARD);
    const Personality personality = GENERATE(Personality::BALANCED, Personality::RECKLESS, Personality::TACTICAL,
                                             Personality::VENGEFUL, Personality::KNOCK_OFF_ARTIST);
    // A grudge an ally earned is none.
    const Taste taste{.difficulty = difficulty, .personality = personality, .grudge = {.team = allied.ally, .worm = 1}};
    const std::int32_t all = allied.health(allied.ally, 1);
    CHECK(worth_of_hurting(allied, allied.ally, 30, taste) < 0);
    CHECK(worth_of_hurting(allied, allied.ally, all, taste) < worth_of_hurting(allied, allied.ally, 30, taste));
    CHECK(worth_of_hurting(allied, allied.enemy, 30, taste) > 0);
    CHECK(worth_of_hurting(allied, allied.other_enemy, all, taste) > 0);
}

TEST_CASE("an ally's health counts as much as the team's own, and as much to a team reckless with its own",
          "[alliance]") {
    const Allied allied;
    // A worm of the team's own that is not the turn's, so where the turn's
    // stands is worth the same.
    const std::uint32_t mate = allied.turn.worm == 1 ? 2 : 1;
    const auto cost = [&](std::uint32_t team, std::uint32_t worm, Personality personality) {
        const Before before = before_of(*allied.state, Weapon::BAZOOKA);
        const Taste taste{.personality = personality};
        const std::int64_t nothing = judge_turn(Weapon::BAZOOKA, before, *allied.state, allied.turn, taste);
        allied.health(team, worm) -= 30;
        const std::int64_t hurt = judge_turn(Weapon::BAZOOKA, before, *allied.state, allied.turn, taste);
        allied.health(team, worm) += 30;
        return nothing - hurt;
    };

    CHECK(cost(allied.ally, 1, Personality::BALANCED) == 30 * OWN_POINT);
    CHECK(cost(allied.turn.team, mate, Personality::BALANCED) == 30 * OWN_POINT);
    CHECK(cost(allied.ally, 1, Personality::RECKLESS) == 30 * OWN_POINT);
    CHECK(cost(allied.turn.team, mate, Personality::RECKLESS) < 30 * OWN_POINT);
}

TEST_CASE("a side is gone with its last worm, whichever of its teams had it", "[alliance]") {
    constexpr std::int64_t SIDE_GONE = 3000;
    const Allied allied;
    const Before before = before_of(*allied.state, Weapon::BAZOOKA);
    const auto worth = [&] { return judge_turn(Weapon::BAZOOKA, before, *allied.state, allied.turn); };
    // One enemy team dead leaves the other to beat; with both, the match is won.
    const std::int64_t start = worth();
    allied.bury(allied.enemy);
    const std::int64_t one_beaten = worth() - start;
    CHECK(one_beaten > 0);
    CHECK(one_beaten < SIDE_GONE);
    allied.bury(allied.other_enemy);
    CHECK(worth() - start > SIDE_GONE + one_beaten);
}

TEST_CASE(
    "a turn with an ally left to win is reasonable though the team's last worm dies in it, and none that costs "
    "the side more than the enemy",
    "[alliance]") {
    const Turn turn{.team = 1, .worm = 1};
    const std::vector<std::size_t> sides{0, 1, 0, 1};
    const std::vector<std::int32_t> before{10, 100, 100, 100};
    CHECK(reasonable_attack(before, std::vector<std::int32_t>{0, 50, 100, 100}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, std::vector<std::int32_t>{0, 50, 0, 100}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, std::vector<std::int32_t>{10, 80, 70, 100}, sides, turn));
    CHECK_FALSE(reasonable_attack(before, std::vector<std::int32_t>{10, 100, 50, 100}, sides, turn));
    CHECK(reasonable_attack(before, std::vector<std::int32_t>{10, 80, 90, 80}, sides, turn));
}

TEST_CASE("the match's sides are its alliances, and team 0 is on none", "[alliance]") {
    const Allied allied;
    CHECK(sides_of(*allied.state) == std::vector<std::size_t>{0, 1, 0, 1});
    CHECK(same_side(*allied.state, 1, 1));
    CHECK(same_side(*allied.state, 1, 3));
    CHECK_FALSE(same_side(*allied.state, 1, 2));
    CHECK_FALSE(same_side(*allied.state, 0, 1));
    CHECK_FALSE(same_side(*allied.state, 0, 0));
    // Two worms of each of the two enemy teams, and none of the ally's.
    CHECK(enemies(*allied.state, allied.turn.team).size() == 4);
}

TEST_CASE("an ally in clear sight is neither a danger nor a shot, and an enemy is both", "[alliance]") {
    const Allied allied;
    allied.clear_land();
    for (std::uint32_t team = 1; team <= TEAMS; ++team) {
        for (std::uint32_t slot = 1; team != allied.turn.team && slot <= 2; ++slot) {
            allied.put(team, slot, EXPOSED_RANGE + 100);
        }
    }

    allied.put(allied.ally, 1, 100);
    CHECK(seen_by(*allied.state, allied.turn) == std::vector<std::int32_t>(TEAMS, 0));
    CHECK(exposure_value(*allied.state, allied.turn) == 0);
    CHECK(setup_value(*allied.state, allied.turn) == 0);
    // The way to the fight goes to an enemy, not to the ally beside it.
    CHECK(approach_value(*allied.state, allied.turn) < 0);

    allied.put(allied.enemy, 1, 100);
    CHECK(seen_by(*allied.state, allied.turn).at(allied.enemy - 1) == 1);
    CHECK(exposure_value(*allied.state, allied.turn) < 0);
    CHECK(setup_value(*allied.state, allied.turn) > 0);
    CHECK(approach_value(*allied.state, allied.turn) == 0);
}

TEST_CASE("a black hole at an ally costs as one at the team's own, and an ally's gun is the side's",
          "[alliance][bt weapons]") {
    const Allied allied;
    allied.clear_land();
    // Only one worm each of the ally and an enemy left, far apart.
    allied.bury(allied.turn.team);
    allied.bury(allied.other_enemy);
    allied.health(allied.ally, 2) = 0;
    allied.health(allied.enemy, 2) = 0;
    allied.put(allied.ally, 1, 100);
    allied.put(allied.enemy, 1, 300);
    constexpr std::int32_t NEAR = 2;
    const auto hazard = [&](wh::sim::BtHazardKind kind, std::uint32_t at_team, std::uint32_t owner) {
        const Place at = place_of(allied.worm(at_team, 1));
        const std::vector hazards{wh::sim::BtHazard{.kind = kind, .x = at.x, .y = at.y, .reach = NEAR, .team = owner}};
        return hazard_value(*allied.state, hazards, allied.turn.team);
    };

    using enum wh::sim::BtHazardKind;
    CHECK(hazard(BLACK_HOLE, allied.ally, 0) == -HOLE_OWN_VALUE);
    CHECK(hazard(BLACK_HOLE, allied.enemy, 0) == HOLE_ENEMY_VALUE);
    CHECK(hazard(SENTRY_GUN, allied.enemy, allied.ally) == SENTRY_ENEMY_VALUE);
    CHECK(hazard(SENTRY_GUN, allied.ally, allied.turn.team) == 0);
    CHECK(hazard(SENTRY_GUN, allied.ally, allied.other_enemy) == -SENTRY_OWN_VALUE);
    CHECK(hazard(SENTRY_GUN, allied.enemy, allied.other_enemy) == 0);
}

TEST_CASE("a turn that took health off an ally alone got nowhere", "[alliance][lull]") {
    const Allied allied;
    const Turn next{.team = allied.enemy, .worm = 1};
    const bool an_ally = GENERATE(true, false);
    const std::uint32_t hurt = an_ally ? allied.ally : allied.other_enemy;
    Lulls lulls;
    lulls.note(*allied.state, allied.turn);
    allied.health(hurt, 1) -= REASONABLE_DAMAGE;
    lulls.note(*allied.state, next);
    CHECK(lulls.of(allied.turn.team).turns == (an_ally ? 1 : 0));
}

TEST_CASE("a team hurt in its ally's turn bears no grudge, and one hurt in an enemy's does", "[alliance][player]") {
    const Allied allied;
    Player player(PlayerOptions{});
    wh::controls::MatchInput input = allied.match.moment().input;
    const auto turn_starts = [&](Turn turn) {
        auto& manager = allied.state->objects.get<wh::sim::Manager>(allied.state->objects.root());
        manager.turn.team = turn.team;
        manager.turn.worm = turn.worm;
        CHECK_FALSE(player.act({.state = *allied.state, .input = input, .devices = allied.match.devices}, input));
    };

    turn_starts({.team = 1, .worm = 1});
    allied.health(2, 1) -= 10;
    allied.health(3, 1) -= 10;
    turn_starts({.team = 2, .worm = 1});
    CHECK(player.grudge(2).team == 1);
    CHECK(player.grudge(3).team == 0);
}

TEST_CASE("an ally's turn is no enemy's reply, and an enemy's costs what it takes off either team of the side",
          "[alliance]") {
    const Allied allied;
    const Moment at = allied.moment();
    CHECK(reply_cost(at, allied.turn.team, TEST_BUDGET) == 0);
    CHECK(reply_cost(at, allied.ally, TEST_BUDGET) == 0);
    // The turn's team as the enemy's enemy: both teams of that side pay.
    const std::int64_t cost = reply_cost(at, allied.enemy, TEST_BUDGET);
    CHECK(cost > 0);
    CHECK(reply_cost(at, allied.other_enemy, TEST_BUDGET) == cost);
}

TEST_CASE("the planner hurts the worms beside its own when they are an enemy's, and not when they are an ally's",
          "[alliance]") {
    const Allied allied;
    const bool an_ally = GENERATE(true, false);
    const Difficulty difficulty = GENERATE(Difficulty::MEDIUM, Difficulty::HARD);
    const std::uint32_t near = an_ally ? allied.ally : allied.enemy;
    allied.put(near, 1, 40);
    allied.put(near, 2, -40);
    const std::vector<std::int32_t> before = healths(*allied.state);
    const Thought thought = think(allied.moment(), allied.turn,
                                  {.most_frames = TEST_BUDGET, .taste = {.difficulty = difficulty}, .rope = true});
    CAPTURE(thought.plan.words);
    CHECK((thought.after.at(near - 1) == before.at(near - 1)) == an_ally);
}

TEST_CASE("the rope's search swings at no ally", "[alliance][rope]") {
    const Allied allied;
    const bool ally_near = GENERATE(true, false);
    // A ledge to swing from; one worm within its reach and every other gone.
    const Place at = place_of(allied.worm(allied.turn.team, allied.turn.worm));
    allied.ledge_above(at);
    allied.bury(allied.ally);
    allied.bury(allied.enemy);
    allied.bury(allied.other_enemy);
    const std::uint32_t near = ally_near ? allied.ally : allied.enemy;
    const std::uint32_t far = allied.other_enemy;
    allied.health(near, 1) = 100;
    allied.health(far, 1) = 100;
    allied.put(near, 1, 80);
    allied.put(far, 1, EXPOSED_RANGE);
    const std::vector<std::int32_t> before = healths(*allied.state);
    const RopeTurns turns = rope_turns(allied.moment(), allied.turn, {.most_frames = TEST_BUDGET / 2});
    if (ally_near) {
        for (const Plan& plan : turns.plans) {
            const Rehearsed done = rehearse(allied.moment(), plan, allied.turn);
            CHECK(done.after.at(near - 1) == before.at(near - 1));
        }
    } else {
        REQUIRE_FALSE(turns.plans.empty());
        const Rehearsed done = rehearse(allied.moment(), turns.plans.front(), allied.turn);
        CHECK(done.after.at(near - 1) < before.at(near - 1));
    }
}
