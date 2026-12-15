// SPDX-License-Identifier: GPL-3.0-or-later
// The hands on the test match's first turn: the item chosen with its key,
// the worm turned and aimed, and a plan stopped where a step cannot be done.
#include <bot_match.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstdlib>
#include <memory>

using namespace wh::bot;

namespace {

// More frames than any of these plans takes.
constexpr std::int32_t MOST_FRAMES = 1000;

// The hands of `plan` played on a copy of the match until they are done.
struct Played {
    std::unique_ptr<Rehearsal> rehearsal;
    Hands hands;
};

Played play(const testing::BotMatch& match, const Plan& plan) {
    Played played{.rehearsal = std::make_unique<Rehearsal>(match.moment()), .hands = Hands(plan, match.turn)};
    for (std::int32_t frame = 0; frame < MOST_FRAMES && !played.hands.done(); ++frame) {
        played.rehearsal->frame(played.hands);
    }

    return played;
}

}  // namespace

TEST_CASE("the hands choose the item with its key, turn the worm and aim it", "[hands]") {
    const testing::BotMatch match;
    const wh::sim::Worm* const before = worm_of(match.live->state(), match.turn.team, match.turn.worm);
    REQUIRE(before != nullptr);
    const std::int32_t way = -before->block.facing;
    const std::int32_t angle = AIM_LEVEL + (30 * AIM_DEGREE);
    const Played played = play(match, {.steps = {select(Weapon::BAZOOKA), face(way), aim(angle)}, .words = "aim"});
    REQUIRE(played.hands.done());
    CHECK_FALSE(played.hands.stopped());
    CHECK(played.hands.at() == 3);
    const wh::sim::MatchState& state = played.rehearsal->state();
    CHECK(weapon_of(state, match.turn.team) == Weapon::BAZOOKA);
    const wh::sim::Worm* const after = worm_of(state, match.turn.team, match.turn.worm);
    REQUIRE(after != nullptr);
    CHECK(after->block.facing == way);
    CHECK(std::abs(after->block.aim_angle - angle) <= AIM_STEP);
}

TEST_CASE("an item its key never comes to stops the plan", "[hands]") {
    const testing::BotMatch match;
    const Played played = play(match, {.steps = {select(Weapon::NUCLEAR_BOMB), tap(Key::SPACE)}, .words = "nuke"});
    CHECK(played.hands.stopped());
    CHECK(played.hands.done());
}

TEST_CASE("an item from the weapon panel the teams have none of stops the plan once the panel is tried", "[hands]") {
    const testing::BotMatch match;
    const Played played = play(match, {.steps = {select(Weapon::CRATESPY)}, .words = "panel"});
    CHECK(played.hands.stopped());
}

TEST_CASE("a wait for a state the worm never takes stops the plan; the other steps run their course", "[hands]") {
    const testing::BotMatch match;
    const Played waited = play(match, {.steps = {wait_for(WormState::NINJA_ROPE, 5), tap(Key::SPACE)}, .words = "w"});
    CHECK(waited.hands.stopped());

    const Played moved = play(match, {.steps = {select(Weapon::BAZOOKA),
                                                {.what = Do::HOLD_TWO, .key = Key::LEFT, .a = 4, .other = Key::UP},
                                                point({.x = 300, .y = 200}),
                                                {.what = Do::POINT_CRATE, .weapon = Weapon::NONE},
                                                hold(Key::RIGHT, 3),
                                                wait(3)},
                                      .words = "moves"});
    CHECK(moved.hands.done());
    CHECK_FALSE(moved.hands.stopped());
    CHECK(moved.hands.at() == 6);
}
