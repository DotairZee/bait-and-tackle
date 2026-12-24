// SPDX-License-Identifier: GPL-3.0-or-later
// What a bot's team has its bench do: which weapons it cares for, how often
// it uses the bench, and that what it orders the bench takes.
#include <wh/bot/arsenal.hh>
#include <wh/bot/crafting.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_setup.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "bot_match.hh"

using namespace wh::bot;
using wh::sim::CraftAction;
using wh::sim::CraftOrder;
using wh::sim::CraftRefusal;

namespace {

// Luck a team always uses its bench on, and never does.
constexpr std::uint32_t LUCKY = 0;
constexpr std::uint32_t UNLUCKY = 99;

testing::BotMatch crafting_match(wh::sim::PartSupply parts) {
    return testing::BotMatch({.bt = {.on = true, .crafting = {.on = true, .starting_parts = parts}}});
}

void give_one(wh::sim::MatchState& state, std::uint32_t team, Weapon weapon) {
    const auto alliance = static_cast<std::uint8_t>(state.settings.roster.at(team - 1).alliance);
    state.bt.inventories.at(alliance).counts.at(wh::ids::bt_weapon_index(weapon)) = 1;
}

}  // namespace

TEST_CASE("a match without crafting has the bot craft nothing", "[crafting]") {
    const testing::BotMatch match({.bt = {.on = true}});
    CHECK_FALSE(craft_choice(match.live->state(), match.turn.team, Difficulty::EXPERT, Personality::BALANCED, LUCKY)
                    .has_value());
}

TEST_CASE("a team with parts makes a weapon it plays, and the bench takes the order", "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::LOTS);
    const wh::sim::MatchState& state = match.live->state();
    for (const Difficulty difficulty : {Difficulty::EASY, Difficulty::MEDIUM, Difficulty::HARD, Difficulty::EXPERT}) {
        for (const Personality personality : {Personality::BALANCED, Personality::RECKLESS, Personality::TACTICAL,
                                              Personality::VENGEFUL, Personality::KNOCK_OFF_ARTIST}) {
            const std::optional<CraftOrder> order =
                craft_choice(state, match.turn.team, difficulty, personality, LUCKY);
            REQUIRE(order.has_value());
            const CraftOrder given = order.value_or(CraftOrder{});
            CHECK(given.team == static_cast<std::int32_t>(match.turn.team));
            CHECK(given.action == CraftAction::MAKE);
            CHECK(craft_worth(given.weapon, personality) > 0);
            CHECK(wh::sim::craft_refusal(state, given) == CraftRefusal::NONE);
        }
    }
}

TEST_CASE("an Easy team's luck chooses what it makes, where a Hard one always makes the best", "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::LOTS);
    const wh::sim::MatchState& state = match.live->state();
    constexpr std::uint32_t NEXT_THING = 100;
    const auto made = [&](Difficulty difficulty, std::uint32_t luck) {
        return craft_choice(state, match.turn.team, difficulty, Personality::BALANCED, luck)
            .value_or(CraftOrder{})
            .weapon;
    };
    CHECK(made(Difficulty::EASY, LUCKY) != made(Difficulty::EASY, LUCKY + NEXT_THING));
    CHECK(made(Difficulty::HARD, LUCKY) == made(Difficulty::HARD, LUCKY + NEXT_THING));
}

TEST_CASE("a team breaks down only what it never plays, and only when it makes nothing", "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::NONE);
    const wh::sim::MatchState& state = match.live->state();
    const std::optional<CraftOrder> order =
        craft_choice(state, match.turn.team, Difficulty::EXPERT, Personality::BALANCED, LUCKY);
    REQUIRE(order.has_value());
    const CraftOrder given = order.value_or(CraftOrder{});
    CHECK(given.action == CraftAction::BREAK_DOWN);
    CHECK(craft_worth(given.weapon, Personality::BALANCED) == 0);
    CHECK(wh::sim::craft_refusal(state, given) == CraftRefusal::NONE);
}

TEST_CASE("a team orders once a turn, or a few times where what its bench makes comes at once", "[crafting]") {
    CHECK(wh::bot::most_orders(wh::sim::CraftingPace::WAIT_A_TURN) == 1);
    CHECK(wh::bot::most_orders(wh::sim::CraftingPace::SAME_TURN) > 1);
}

TEST_CASE("a weaker team leaves its bench alone more often", "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::LOTS);
    const wh::sim::MatchState& state = match.live->state();
    const auto uses = [&](Difficulty difficulty) {
        return craft_choice(state, match.turn.team, difficulty, Personality::BALANCED, UNLUCKY).has_value();
    };
    CHECK_FALSE(uses(Difficulty::EASY));
    CHECK_FALSE(uses(Difficulty::HARD));
    CHECK(uses(Difficulty::EXPERT));
    CHECK(craft_chance(Difficulty::EASY).make < craft_chance(Difficulty::MEDIUM).make);
    CHECK(craft_chance(Difficulty::MEDIUM).make < craft_chance(Difficulty::HARD).make);
    CHECK(craft_chance(Difficulty::HARD).break_down < craft_chance(Difficulty::EXPERT).break_down);
}

TEST_CASE("each personality cares the more for the weapons that suit it", "[crafting]") {
    CHECK(craft_worth(Weapon::ALLOY_BAT, Personality::KNOCK_OFF_ARTIST) >
          craft_worth(Weapon::ALLOY_BAT, Personality::BALANCED));
    CHECK(craft_worth(Weapon::WORMAGEDDON, Personality::RECKLESS) >
          craft_worth(Weapon::WORMAGEDDON, Personality::BALANCED));
    CHECK(craft_worth(Weapon::JET_PACK, Personality::TACTICAL) > craft_worth(Weapon::JET_PACK, Personality::BALANCED));
    CHECK(craft_worth(Weapon::BAZOOKA_PIE, Personality::TACTICAL) ==
          craft_worth(Weapon::BAZOOKA_PIE, Personality::BALANCED));
    // What it never plays, and what is never made.
    CHECK(craft_worth(Weapon::FREEZE, Personality::BALANCED) == 0);
    CHECK(craft_worth(Weapon::SKIP_GO, Personality::BALANCED) == 0);
    CHECK(craft_worth(Weapon::STEAL, Personality::BALANCED) == 0);
}

TEST_CASE("a crafted weapon is played as the one it is made after", "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::SOME);
    const wh::sim::MatchState& state = match.live->state();
    for (std::size_t kind = wh::ids::WEAPON_COUNT + wh::ids::BT_WEAPON_COUNT;
         kind < wh::ids::WEAPON_COUNT + wh::ids::BT_WEAPON_COUNT + wh::ids::CRAFTED_WEAPON_COUNT; ++kind) {
        const Weapon weapon = wh::sim::weapon_kind(kind);
        const Weapon base = wh::ids::crafted_from(weapon);
        CAPTURE(kind);
        CHECK(base != weapon);
        CHECK(use_of(state, weapon) == use_of(state, base));
        CHECK(attacks_with(weapon) == attacks_with(base));
    }
}

TEST_CASE("a team moves with its crafted tool once it has one, and every crafted weapon's plans choose it",
          "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::LOTS);
    const auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    for (const auto& [tool, crafted] :
         {std::pair(Weapon::BLOW_TORCH, Weapon::FULL_BLOW_TORCH), std::pair(Weapon::TELEPORT, Weapon::SAFE_TELEPORT)}) {
        CAPTURE(tool);
        CHECK(tool_held(*state, match.turn.team, tool) == tool);
        give_one(*state, match.turn.team, crafted);
        CHECK(tool_held(*state, match.turn.team, tool) == crafted);
    }

    CHECK(tool_held(*state, match.turn.team, Weapon::JET_PACK) == Weapon::JET_PACK);
    for (std::size_t kind = 1; kind < wh::sim::kind_count(state->setup); ++kind) {
        const Weapon weapon = wh::sim::weapon_kind(kind);
        if (!wh::ids::crafted_weapon(weapon)) {
            continue;
        }

        CAPTURE(weapon);
        const std::vector<Plan> plans = plans_for(weapon, use_of(*state, weapon), *state, match.turn, {});
        REQUIRE_FALSE(plans.empty());
        for (const Plan& plan : plans) {
            const auto chosen = std::ranges::find(plan.steps, Do::SELECT, &Step::what);
            REQUIRE(chosen != plan.steps.end());
            CHECK(chosen->weapon == weapon);
        }
    }
}

TEST_CASE("the hands fire each of a crafted weapon's shots in one turn", "[crafting]") {
    const testing::BotMatch match = crafting_match(wh::sim::PartSupply::LOTS);
    constexpr std::int32_t MOST_FRAMES = 4000;
    // The test game's Double Prod has no pictures to end its push with.
    const auto [weapon, shots] =
        GENERATE(std::pair(Weapon::TRIPLE_BARREL_SHOTGUN, 3), std::pair(Weapon::LASER_SHOTGUN, 2));
    CAPTURE(weapon);
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    give_one(*state, match.turn.team, weapon);
    Rehearsal rehearsal({.state = *state,
                         .input = match.live->moment().input,
                         .devices = match.live->moment().devices,
                         .now_ms = match.live->moment().now_ms});
    const std::vector<Plan> plans = plans_for(weapon, use_of(*state, weapon), *state, match.turn, {});
    Hands hands(plans.back(), match.turn);
    std::int32_t fired = 0;
    // The last shot is out a little after the hands are done with it.
    constexpr std::int32_t LAST_SHOT_FRAMES = 100;
    std::int32_t left = LAST_SHOT_FRAMES;
    for (std::int32_t frame = 0; frame < MOST_FRAMES && left > 0; ++frame) {
        rehearsal.frame(hands);
        left -= hands.done() ? 1 : 0;
        const wh::sim::Worm* const worm = worm_of(rehearsal.state(), match.turn.team, match.turn.worm);
        if (worm != nullptr) {
            fired = std::max(fired, worm->block.shots);
        }
    }

    CHECK(hands.done());
    CHECK_FALSE(hands.stopped());
    CHECK(fired == shots);
}
