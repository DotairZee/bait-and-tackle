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
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/crate_kind.hh>
#include <wh/sim/state/match_setup.hh>
#include <wh/sim/state/weapon_def.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <variant>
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

TEST_CASE("with luck of its own a rehearsal guesses what chance decides and what an unspied utility crate holds",
          "[choice]") {
    CHECK(luck_after(0, 0) != 0);
    CHECK(luck_after(7, 1) != luck_after(7, 2));
    CHECK(luck_after(7, 1) != luck_after(8, 1));

    const testing::BotMatch match;
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const auto add_crate = [&state](wh::sim::CrateKind kind, Weapon weapon) {
        wh::sim::Crate crate{};
        crate.block.contents.kind = kind;
        crate.block.contents.weapon = weapon;
        static_cast<void>(state->objects.add(state->objects.root(), crate));
    };

    add_crate(wh::sim::CrateKind::UTILITY, Weapon::CRATE_SHOWER);
    add_crate(wh::sim::CrateKind::WEAPON, Weapon::BANANA_BOMB);
    const Moment from = match.moment();
    const auto seen = [&](std::uint32_t luck) {
        return std::make_unique<Rehearsal>(Moment{.state = *state,
                                                  .input = from.input,
                                                  .devices = from.devices,
                                                  .now_ms = from.now_ms,
                                                  .timing = from.timing,
                                                  .online = from.online,
                                                  .luck = luck});
    };
    const auto crates = [](const wh::sim::MatchState& seen_state) {
        std::vector<Weapon> held;
        for (const auto& node : seen_state.objects) {
            if (const auto* const crate = std::get_if<wh::sim::Crate>(&node.kind); crate != nullptr) {
                held.push_back(crate->block.contents.weapon);
            }
        }

        return held;
    };

    // Without luck the copy is the match itself.
    const auto foreseen = seen(0);
    CHECK(foreseen->state().data.random.match_random == state->data.random.match_random);
    CHECK(foreseen->state().data.random.secondary_random == state->data.random.secondary_random);
    CHECK(crates(foreseen->state()) == std::vector{Weapon::CRATE_SHOWER, Weapon::BANANA_BOMB});

    // With it, the generators are its own; a weapon crate's weapon shows on
    // the crate, a utility crate's is guessed.
    bool guessed_another = false;
    for (std::uint32_t luck = 1; luck <= 8; ++luck) {
        const auto guessed = seen(luck);
        CHECK(guessed->state().data.random.match_random == luck_after(luck, 1));
        CHECK(guessed->state().data.random.secondary_random == luck_after(luck, 2));
        const std::vector<Weapon> held = crates(guessed->state());
        REQUIRE(held.size() == 2);
        CHECK(held[0] >= Weapon::JET_PACK);
        CHECK(held[0] <= Weapon::CRATE_SHOWER);
        CHECK(held[1] == Weapon::BANANA_BOMB);
        guessed_another = guessed_another || held[0] != Weapon::CRATE_SHOWER;
    }

    CHECK(guessed_another);

    // The team's Crate Spy shows what the crates hold.
    const auto bit = static_cast<std::uint32_t>(wh::sim::weapon_def(state->setup, Weapon::CRATESPY).parameter) & 0x1FU;
    state->data.teams.teams.at(match.turn.team - 1).flags |= 1U << bit;
    CHECK(crates(seen(5)->state()) == std::vector{Weapon::CRATE_SHOWER, Weapon::BANANA_BOMB});
}
