// SPDX-License-Identifier: GPL-3.0-or-later
// How each item is used, and the plans the bot makes for each use.
#include <bot_match.hh>

#include <wh/bot/item_plans.hh>
#include <wh/bot/plan.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <vector>

using namespace wh::bot;

TEST_CASE("an item's use follows its aim and how it fires", "[plans]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    CHECK(use_of(state, Weapon::BAZOOKA) == Use::CHARGED);
    CHECK(use_of(state, Weapon::GRENADE) == Use::CHARGED);
    CHECK(use_of(state, Weapon::SHOTGUN) == Use::SHOT);
    CHECK(use_of(state, Weapon::DYNAMITE) == Use::PLACED);
    CHECK(use_of(state, Weapon::AIR_STRIKE) == Use::TARGETED);
    CHECK(use_of(state, Weapon::FIRE_PUNCH) == Use::IN_PLACE);
    CHECK(use_of(state, Weapon::SKIP_GO) == Use::IN_PLACE);
    CHECK(use_of(state, Weapon::MINE) == Use::MINE);
    CHECK(use_of(state, Weapon::BLOW_TORCH) == Use::BLOWTORCH);
    CHECK(use_of(state, Weapon::TELEPORT) == Use::TELEPORT);
    CHECK(use_of(state, Weapon::GIRDER) == Use::GIRDER);
    CHECK(use_of(state, Weapon::BRIDGEKIT) == Use::GIRDER);
    CHECK(use_of(state, Weapon::NINJA_ROPE) == Use::ROPE);
    CHECK(use_of(state, Weapon::JET_PACK) == Use::JET_PACK);
    CHECK(use_of(state, Weapon::BUNGEE) == Use::BUNGEE);
    CHECK(use_of(state, Weapon::PARACHUTE) == Use::PARACHUTE);
    CHECK(use_of(state, Weapon::SUPER_SHEEP) == Use::FLIER);
    CHECK(use_of(state, Weapon::AQUA_SHEEP) == Use::FLIER);
    CHECK(use_of(state, Weapon::HOMING_MISSILE) == Use::HOMING);
    CHECK(use_of(state, Weapon::MAGIC_BULLET) == Use::HOMING);
    CHECK(use_of(state, Weapon::DAMAGEX2) == Use::DOUBLED);
    CHECK(use_of(state, Weapon::CRATESPY) == Use::FROM_CRATE);
    CHECK(use_of(state, Weapon::CRATE_SHOWER) == Use::FROM_CRATE);
}

TEST_CASE("every use but those that need a crate or a rope's catch has plans, each choosing its item first",
          "[plans]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const auto [weapon, use] = GENERATE(table<Weapon, Use>({
        {Weapon::BAZOOKA, Use::CHARGED},
        {Weapon::GRENADE, Use::CHARGED},
        {Weapon::SUPER_BANANA, Use::CHARGED},
        {Weapon::HOMING_MISSILE, Use::HOMING},
        {Weapon::UZI, Use::SHOT},
        {Weapon::DYNAMITE, Use::PLACED},
        {Weapon::SUPER_SHEEP, Use::FLIER},
        {Weapon::AIR_STRIKE, Use::TARGETED},
        {Weapon::FIRE_PUNCH, Use::IN_PLACE},
        {Weapon::MINE, Use::MINE},
        {Weapon::BLOW_TORCH, Use::BLOWTORCH},
        {Weapon::TELEPORT, Use::TELEPORT},
        {Weapon::GIRDER, Use::GIRDER},
        {Weapon::JET_PACK, Use::JET_PACK},
        {Weapon::BUNGEE, Use::BUNGEE},
        {Weapon::PARACHUTE, Use::PARACHUTE},
        {Weapon::DAMAGEX2, Use::DOUBLED},
    }));
    const std::vector<Plan> plans = plans_for(weapon, use, state, match.turn, {});
    REQUIRE_FALSE(plans.empty());
    for (const Plan& plan : plans) {
        REQUIRE_FALSE(plan.steps.empty());
        REQUIRE_FALSE(plan.words.empty());
        const auto chosen = std::ranges::find(plan.steps, Do::SELECT, &Step::what);
        REQUIRE(chosen != plan.steps.end());
        CHECK(chosen->weapon == weapon);
    }
}

TEST_CASE("the utilities from crates have no plan while no crate lies on the map", "[plans]") {
    const testing::BotMatch match;
    CHECK(plans_for(Weapon::CRATESPY, Use::FROM_CRATE, match.live->state(), match.turn, {}).empty());
}

TEST_CASE("the rope's plans start from the aims it catches at, and each lets go with the jump key", "[plans]") {
    const testing::BotMatch match;
    CHECK(plans_for(Weapon::NINJA_ROPE, Use::ROPE, match.live->state(), match.turn, {}).empty());
    const std::array catches{RopeAim{.way = -1, .degrees = 40}, RopeAim{.way = 1, .degrees = 72}};
    const std::vector<Plan> plans = plans_for(Weapon::NINJA_ROPE, Use::ROPE, match.live->state(), match.turn, catches);
    REQUIRE_FALSE(plans.empty());
    for (const Plan& plan : plans) {
        CHECK(plan.steps.back().what == Do::TAP);
        CHECK(plan.steps.back().key == Key::RETURN);
    }

    const std::vector<Step> thrown = rope_throw(catches[0]);
    CHECK(thrown.back().what == Do::WAIT_STATE);
    CHECK(rope_aims().size() == 38);
}
