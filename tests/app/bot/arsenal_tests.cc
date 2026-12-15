// SPDX-License-Identifier: GPL-3.0-or-later
// The arsenal planner on the test match's first turn: a plan chosen within
// its budget, the same each time, that leaves the match its rehearsal said;
// the items it attacks with; and a turn judged by what it did to each side.
#include <bot_match.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/choice.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/sim/checksum/match_checksum.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

using namespace wh::bot;

namespace {

// Enough for a few dozen plans, as the test match's worms stay down.
constexpr std::int64_t TEST_BUDGET = 150'000;

}  // namespace

TEST_CASE("the planner attacks with the weapons, not the tools, the utilities or Skip Go", "[arsenal]") {
    CHECK(attacks_with(Weapon::BAZOOKA));
    CHECK(attacks_with(Weapon::SUPER_SHEEP));
    CHECK(attacks_with(Weapon::AIR_STRIKE));
    CHECK(attacks_with(Weapon::FIRE_PUNCH));
    CHECK_FALSE(attacks_with(Weapon::NONE));
    CHECK_FALSE(attacks_with(Weapon::NINJA_ROPE));
    CHECK_FALSE(attacks_with(Weapon::SKIP_GO));
    CHECK_FALSE(attacks_with(Weapon::INVISIBILITY));
    CHECK_FALSE(attacks_with(Weapon::MINE));
}

TEST_CASE("a turn thought through within its budget plays as its rehearsal said, and thinks the same again",
          "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought thought = think(from, match.turn, {.most_frames = TEST_BUDGET});
    REQUIRE_FALSE(thought.plan.steps.empty());
    CHECK((attacks_with(thought.weapon) || thought.weapon == Weapon::SKIP_GO));
    CHECK(thought.plans_tried > 1);
    CHECK(thought.frames >= TEST_BUDGET);
    CHECK(thought.frames < TEST_BUDGET + (std::int64_t{2} * MOST_REHEARSAL_FRAMES) + ROUND_END_FRAMES);

    const Rehearsed again = rehearse(from, thought.plan, match.turn);
    CHECK(again.checksum == thought.checksum);
    CHECK(again.after == thought.after);

    const Thought twice = think(from, match.turn, {.most_frames = TEST_BUDGET});
    CHECK(twice.plan.words == thought.plan.words);
    CHECK(twice.value == thought.value);
}

TEST_CASE("a bigger budget tunes the best plans: never worse than the coarse pass alone", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought small = think(from, match.turn, {.most_frames = TEST_BUDGET});
    const Thought big = think(from, match.turn, {.most_frames = 4 * TEST_BUDGET});
    CHECK(big.value >= small.value);
    CHECK(big.plans_tried > small.plans_tried);
}

TEST_CASE("with no budget the planner tries one plan, and skips the turn if that is worth less", "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const wh::sim::Worm* const worm = worm_of(state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    // A skipped turn leaves the worm where it stands.
    const std::int64_t skipped = -(nearest(place_of(*worm), enemies(state, match.turn.team)) / 10);
    const Thought thought = think(match.moment(), match.turn, {.most_frames = 1});
    CHECK(thought.plans_tried >= 1);
    CHECK(thought.value >= skipped);
    if (thought.weapon == Weapon::SKIP_GO) {
        CHECK(thought.plan.words == "skip the turn");
        CHECK(thought.value == skipped);
    }
}

TEST_CASE("a coarse set of plans is smaller than a drill's for the aimed items, the same for the others", "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    CHECK(coarse_plans(Weapon::BAZOOKA, Use::CHARGED, state, match.turn).size() <
          plans_for(Weapon::BAZOOKA, Use::CHARGED, state, match.turn, {}).size());
    CHECK(coarse_plans(Weapon::GRENADE, Use::CHARGED, state, match.turn).size() <
          plans_for(Weapon::GRENADE, Use::CHARGED, state, match.turn, {}).size());
    CHECK(coarse_plans(Weapon::SHEEP_LAUNCHER, Use::CHARGED, state, match.turn).size() == std::size_t{2} * 8 * 4 * 2);
    CHECK(coarse_plans(Weapon::SHOTGUN, Use::SHOT, state, match.turn).size() <
          plans_for(Weapon::SHOTGUN, Use::SHOT, state, match.turn, {}).size());
    CHECK(coarse_plans(Weapon::DYNAMITE, Use::PLACED, state, match.turn).size() ==
          plans_for(Weapon::DYNAMITE, Use::PLACED, state, match.turn, {}).size());
}

TEST_CASE("a turn is judged by the health and worms each side lost, and how near the worm ends", "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const wh::sim::Worm* const worm = worm_of(state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const std::int64_t away = nearest(place_of(*worm), enemies(state, match.turn.team)) / 10;
    Before before = before_of(state, Weapon::BAZOOKA);
    CHECK(before.alive == alive_worms(state));
    CHECK(judge_turn(Weapon::BAZOOKA, before, state, match.turn) == -away);

    const std::size_t own = match.turn.team - 1;
    const std::size_t other = 1 - own;
    // As if each side had had 20 more points and one more worm before.
    for (std::size_t team = 0; team < 2; ++team) {
        before.health[team] += 20;
        before.alive[team] += 1;
    }

    CHECK(judge_turn(Weapon::BAZOOKA, before, state, match.turn) == (10 * 20) + 400 - (15 * 20) - 600 - away);
    // The other side's worms all dead: their health and worms, and the side.
    auto after = std::make_unique<wh::sim::MatchState>(state);
    std::int64_t lost = 0;
    for (auto& enemy : after->data.teams.teams[other].worms) {
        lost += std::max(enemy.health, 0);
        enemy.health = 0;
    }

    const Before was = before_of(state, Weapon::BAZOOKA);
    CHECK(judge_turn(Weapon::BAZOOKA, was, *after, match.turn) ==
          (10 * lost) + (400 * std::int64_t{was.alive[other]}) + 3000);
}
