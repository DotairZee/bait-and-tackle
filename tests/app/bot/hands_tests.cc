// SPDX-License-Identifier: GPL-3.0-or-later
// The hands on the test match's first turn: the item chosen with its key,
// the worm turned and aimed, a plan stopped where a step cannot be done, and
// the arrow keys of KEYS steps held from one step to the next.
#include <bot_match.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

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

    // With no shot out there is nothing to wait for; one just fired takes
    // longer than this to be over.
    CHECK_FALSE(play(match, {.steps = {wait_for_shot(5)}, .words = "w"}).hands.stopped());
    const Played shot =
        play(match, {.steps = {select(Weapon::SHOTGUN), tap(Key::SPACE), wait_for_shot(5)}, .words = "w"});
    CHECK(shot.hands.stopped());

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

TEST_CASE("arrow keys of KEYS steps stay down from one step to the next, and come up as a tap goes down", "[hands]") {
    const testing::BotMatch match;
    const Moment moment = match.moment();
    wh::controls::MatchInput input = moment.input;
    wh::controls::Devices devices = moment.devices;
    Hands hands({.steps = {keys(ARROW_LEFT, 3), keys(ARROW_LEFT | ARROW_UP, 2), tap(Key::SPACE)}, .words = {}},
                match.turn);
    std::vector<std::array<bool, 3>> down;
    for (std::int32_t frame = 0; frame < 7; ++frame) {
        hands.act(match.live->state(), input, devices);
        down.push_back({devices.down(Key::LEFT), devices.down(Key::UP), devices.down(Key::SPACE)});
    }

    // Left down from the first frame to the fifth, pressed once; up with it
    // for the last two; Space in the sixth, as the arrows come up.
    CHECK(down == std::vector<std::array<bool, 3>>{{true, false, false},
                                                   {true, false, false},
                                                   {true, false, false},
                                                   {true, true, false},
                                                   {true, true, false},
                                                   {false, false, true},
                                                   {false, false, false}});
    CHECK(devices.presses(Key::LEFT) == 1);
    for (std::int32_t frame = 0; frame < KEY_GAP; ++frame) {
        hands.act(match.live->state(), input, devices);
    }

    CHECK(hands.idle());
}

TEST_CASE("hands that start with arrows down find them, and let them up for a step of another kind", "[hands]") {
    const testing::BotMatch match;
    const Moment moment = match.moment();
    wh::controls::MatchInput input = moment.input;
    wh::controls::Devices devices = moment.devices;
    static_cast<void>(devices.apply(wh::controls::KeyEvent{.key = Key::LEFT, .down = true}));

    // A plan ended by a KEYS step rests with its arrows down.
    Hands turning({.steps = {keys(ARROW_RIGHT, 1)}, .words = {}}, match.turn);
    turning.act(match.live->state(), input, devices);
    CHECK_FALSE(devices.down(Key::LEFT));
    CHECK(devices.down(Key::RIGHT));
    CHECK(turning.idle());

    // The next hands let the arrows up before a wait, then keep the gap.
    Hands waiting({.steps = {wait(0)}, .words = {}}, match.turn);
    waiting.act(match.live->state(), input, devices);
    CHECK_FALSE(devices.down(Key::RIGHT));
    CHECK_FALSE(waiting.done());
    for (std::int32_t frame = 0; frame < KEY_GAP + 1; ++frame) {
        waiting.act(match.live->state(), input, devices);
    }

    CHECK(waiting.idle());
}

TEST_CASE("a key tapped with KEYS steps goes down and up while the arrows stay down", "[hands]") {
    const testing::BotMatch match;
    const Moment moment = match.moment();
    wh::controls::MatchInput input = moment.input;
    wh::controls::Devices devices = moment.devices;
    Hands hands({.steps = {keys(ARROW_RIGHT, 2), keys(ARROW_RIGHT, 3, Key::RETURN), keys(ARROW_RIGHT, 1, Key::F1)},
                 .words = {}},
                match.turn);
    std::vector<std::array<bool, 3>> down;
    for (std::int32_t frame = 0; frame < 7; ++frame) {
        hands.act(match.live->state(), input, devices);
        down.push_back({devices.down(Key::RIGHT), devices.down(Key::RETURN), devices.down(Key::F1)});
    }

    // Return down in the third frame only; F1, a step of one frame, down in
    // the sixth and up in the seventh, as the arrows of the plan's last KEYS
    // step rest down.
    CHECK(down == std::vector<std::array<bool, 3>>{{true, false, false},
                                                   {true, false, false},
                                                   {true, true, false},
                                                   {true, false, false},
                                                   {true, false, false},
                                                   {true, false, true},
                                                   {true, false, false}});
    CHECK(devices.presses(Key::RIGHT) == 1);
    CHECK(devices.presses(Key::RETURN) == 1);
    CHECK(devices.presses(Key::F1) == 1);
}
