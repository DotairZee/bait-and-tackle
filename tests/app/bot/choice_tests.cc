// SPDX-License-Identifier: GPL-3.0-or-later
// The bot's choice on the test match's first turn: plans tried on
// rehearsals and the best kept, and a chosen plan played again on a copy
// leaving the match its rehearsal left.
#include <bot_match.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/sim/checksum/match_checksum.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

using namespace wh::bot;

namespace {

// The frames a turn's plan and what follows it take, at most, in a test.
constexpr std::int32_t TURN_FRAMES = MOST_REHEARSAL_FRAMES;

// `plan` played on a copy of `from` until the next turn starts or the round
// ends.
std::unique_ptr<Rehearsal> played(const Moment& from, const Plan& plan, Turn turn) {
    auto rehearsal = std::make_unique<Rehearsal>(from);
    Hands hands(plan, turn);
    bool between = false;
    for (std::int32_t frame = 0; frame < TURN_FRAMES; ++frame) {
        rehearsal->frame(hands);
        const std::uint32_t next = playing_team(rehearsal->state());
        between = between || next == 0;
        if (round_over(rehearsal->state()) || (between && next != 0)) {
            break;
        }
    }

    return rehearsal;
}

}  // namespace

TEST_CASE("the best of a turn's plans leaves the match its rehearsal said it would", "[choice]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    std::vector<Plan> plans = plans_for(Weapon::BAZOOKA, Use::CHARGED, from.state, match.turn, {});
    REQUIRE(plans.size() > 4);
    plans.resize(4);
    const Tried best = choose(from, plans, Weapon::BAZOOKA, Use::CHARGED, match.turn);
    REQUIRE(best.plan < plans.size());
    CHECK(best.value >= USED_VALUE - (std::int64_t{20} * 300));
    CHECK(best.after.size() == 2);
    CHECK_FALSE(best.stopped);
    CHECK(best.hung_plans == 0);

    const auto again = played(from, plans[best.plan], match.turn);
    CHECK(wh::sim::match_checksum(again->state()) == best.checksum);
    CHECK(healths(again->state()) == best.after);
    // The shot ended the turn, and hurt someone: the test folder's worms,
    // one-frame sprites, stay down where they land.
    CHECK(turn_of(again->state()).team == 0);
    CHECK(best.after != healths(from.state));
}

TEST_CASE("the rope catches only at the aims where it hangs the worm", "[choice]") {
    const testing::BotMatch match;
    const std::vector<RopeAim> catches = rope_catches(match.moment(), match.turn);
    CHECK(catches.size() <= rope_aims().size());
    for (const RopeAim at : catches) {
        CHECK((at.way == -1 || at.way == 1));
    }
}

TEST_CASE("a rehearsal counts how near the turn's shots came to an enemy worm", "[choice]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const std::vector<Place> targets = enemies(from.state, match.turn.team);
    // No weapon is out as the turn starts.
    CHECK(nearest_shot(from.state, targets) == nearest({}, {}));
    std::vector<Plan> plans = plans_for(Weapon::BAZOOKA, Use::CHARGED, from.state, match.turn, {});
    REQUIRE(plans.size() > 4);
    plans.resize(4);
    const Tried best = choose(from, plans, Weapon::BAZOOKA, Use::CHARGED, match.turn);
    REQUIRE(best.plan < plans.size());
    // The test match's best shot goes off at the barrel, and counts from
    // where the worm stands, as a turn that fires nothing does.
    const wh::sim::Worm* const worm = worm_of(from.state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const std::int32_t stands = nearest(place_of(*worm), targets);
    const Rehearsed shot = rehearse(from, plans[best.plan], match.turn);
    CHECK(shot.closest == stands);
    CHECK(fly(from, plans[best.plan], match.turn).closest == stands);
    const Rehearsed walk = rehearse(from, {.steps = {hold(Key::LEFT, 20)}, .words = "walk"}, match.turn);
    CHECK(walk.closest == stands);
    // A shot up and away is seen in flight, and flown for a few hundred
    // frames where the turn played out takes more.
    const Plan lob{
        .steps = {select(Weapon::BAZOOKA), face(1), aim(AIM_LEVEL + (60 * AIM_DEGREE)), hold(Key::SPACE, 30)},
        .words = "lob"};
    const Flight flight = fly(from, lob, match.turn);
    CHECK_FALSE(flight.stopped);
    CHECK(flight.closest < nearest({}, {}));
    CHECK(flight.frames < rehearse(from, lob, match.turn).frames);
}
