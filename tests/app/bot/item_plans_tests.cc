// SPDX-License-Identifier: GPL-3.0-or-later
// How each item is used, the plans the bot makes for each use, and the
// places a worm travels to.
#include <bot_match.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/position.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/turn_record.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/match.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace wh::bot;

TEST_CASE("Bait & Tackle's weapons are used as the weapons they grew from", "[plans][bt weapons]") {
    const testing::BotMatch match({.bt = {.on = true}});
    const wh::sim::MatchState& state = match.live->state();
    // Its worm marks a target the bomblets turn toward.
    CHECK(use_of(state, Weapon::HOMING_CLUSTER_BOMB) == Use::HOMING);
    CHECK(use_of(state, Weapon::HOMING_AIR_STRIKE) == Use::TARGETED);
    CHECK(use_of(state, Weapon::BOOMERANG) == Use::CHARGED);
    CHECK(use_of(state, Weapon::STICKY_GRENADE) == Use::CHARGED);
    CHECK(use_of(state, Weapon::BLACK_HOLE_GRENADE) == Use::CHARGED);
    CHECK(use_of(state, Weapon::SENTRY_GUN) == Use::PLACED);
    CHECK(use_of(state, Weapon::BUFFALO_OF_LIES) == Use::PLACED);
    CHECK(use_of(state, Weapon::CLONED_SHEEP) == Use::PLACED);
    for (const Weapon weapon : {Weapon::HOMING_CLUSTER_BOMB, Weapon::STICKY_GRENADE, Weapon::SENTRY_GUN}) {
        CAPTURE(weapon);
        CHECK_FALSE(coarse_plans(weapon, use_of(state, weapon), state, match.turn).empty());
        CHECK_FALSE(plans_for(weapon, use_of(state, weapon), state, match.turn, {}).empty());
    }
}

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
        {Weapon::SHEEP_LAUNCHER, Use::CHARGED},
        {Weapon::DYNAMITE, Use::PLACED},
        {Weapon::SHEEP, Use::PLACED},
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

TEST_CASE("a walker the fire key sets off is watched in some plans, and what only its fuse sets off in none",
          "[plans]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const auto watching = [&](Weapon weapon) {
        const std::vector<Plan> plans = coarse_plans(weapon, use_of(state, weapon), state, match.turn);
        return std::ranges::count_if(
            plans, [](const Plan& plan) { return std::ranges::contains(plan.steps, Do::WATCH, &Step::what); });
    };
    CHECK(watching(Weapon::SHEEP) > 0);
    CHECK(watching(Weapon::SHEEP_LAUNCHER) > 0);
    CHECK(watching(Weapon::DYNAMITE) == 0);
}

TEST_CASE("a weapon that picks a worm is clicked on one, and a strike beside it too", "[plans]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    // Whether every click of the weapon's plans is on an enemy worm.
    const auto all_on_worms = [&](Weapon weapon) {
        const std::vector<Plan> plans = plans_for(weapon, Use::TARGETED, state, match.turn, {});
        REQUIRE_FALSE(plans.empty());
        const std::vector<Place> others = enemies(state, match.turn.team);
        return std::ranges::all_of(plans, [&others](const Plan& plan) {
            const auto click = std::ranges::find(plan.steps, Do::POINT, &Step::what);
            return click != plan.steps.end() && std::ranges::any_of(others, [&click](Place enemy) {
                       return enemy.x == click->a && enemy.y == click->b;
                   });
        });
    };
    CHECK(all_on_worms(Weapon::MARKED_FOR_DEATH));
    CHECK(all_on_worms(Weapon::STEAL));
    CHECK_FALSE(all_on_worms(Weapon::AIR_STRIKE));
}

TEST_CASE("each shot a gun or a bow is allowed a turn leaves it", "[plans]") {
    const testing::BotMatch match;
    const auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const Weapon weapon = GENERATE(Weapon::SHOTGUN, Weapon::LONGBOW);
    CAPTURE(weapon);
    for (wh::sim::AllianceInventory& inventory : state->data.teams.inventories) {
        inventory.counts[wh::ids::weapon_index(weapon)] = 2;
    }

    const TurnRecord begun = record_of(*state, match.turn);
    const Moment live = match.moment();
    const Moment from{
        .state = *state, .input = live.input, .devices = live.devices, .now_ms = live.now_ms, .record = &begun};
    const std::vector<Plan> plans = coarse_plans(weapon, use_of(*state, weapon), *state, match.turn);
    REQUIRE_FALSE(plans.empty());
    for (const Plan& plan : plans) {
        INFO(plan.words);
        const Rehearsed done = rehearse(from, plan, match.turn);
        // A shot that hurts the worm itself ends its turn.
        if (health_of(done.rehearsal->state(), match.turn.team, match.turn.worm) ==
            health_of(*state, match.turn.team, match.turn.worm)) {
            CHECK_FALSE(done.stopped);
            CHECK(done.rehearsal->record()->shots.size() == 2);
        }
    }
}

TEST_CASE("a worm travels to standing room within reach of an enemy worm, the Teleport too", "[plans]") {
    const testing::BotMatch match;
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    wh::sim::CollisionMask& mask = state->landscape.mask;
    // A flat floor across the map and nothing else; the water far below.
    std::ranges::fill(mask.rows, std::uint8_t{0});
    const std::int32_t floor = mask.height / 2;
    for (std::int32_t x = 0; x < mask.width; ++x) {
        const std::size_t at = (static_cast<std::size_t>(floor) * mask.stride) + static_cast<std::size_t>(x / 8);
        mask.rows.at(at) = static_cast<std::uint8_t>(mask.rows.at(at) | (1U << (x % 8)));
    }

    state->data.frame.water_level = mask.height + 1000;
    const std::vector<Place> others = enemies(*state, match.turn.team);
    REQUIRE_FALSE(others.empty());
    const std::vector<Place> spots = travel_spots(*state, match.turn.team, false);
    REQUIRE_FALSE(spots.empty());
    CHECK(spots.size() <= MOST_SPOTS);
    for (std::size_t index = 0; index < spots.size(); ++index) {
        INFO(spots[index].x);
        CHECK(spots[index].y == floor - 10);
        CHECK(nearest(spots[index], others) >= SPOT_NEAREST);
        CHECK(nearest(spots[index], others) <= SPOT_FARTHEST);
        for (std::size_t other = 0; other < index; ++other) {
            CHECK(distance(spots[index], spots[other]) >= SPOT_SPACING);
        }
    }

    const std::vector<Plan> teleports = teleport_travel_plans(*state, match.turn, false);
    REQUIRE(teleports.size() == spots.size());
    CHECK(teleports.front().steps.front().what == Do::SELECT);
    CHECK(teleports.front().steps.front().weapon == Weapon::TELEPORT);
    CHECK(teleports.front().steps[2].a == spots.front().x);

    // Under the water there is no room to stand.
    state->data.frame.water_level = 0;
    CHECK(travel_spots(*state, match.turn.team, false).empty());
}

TEST_CASE(
    "a worm that travels for a shot tries a place with an enemy worm in clear sight and one behind the land by turns",
    "[plans]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const std::vector<Place> others = enemies(state, match.turn.team);
    const auto blind = [&state, &others](Place spot) {
        return std::ranges::none_of(others, [&state, spot](Place enemy) { return clear_between(state, spot, enemy); });
    };
    const std::vector<Place> spots = travel_spots(state, match.turn.team, true);
    REQUIRE_FALSE(spots.empty());
    REQUIRE(spots.size() >= 4);
    for (std::size_t index = 0; index < 4; ++index) {
        CHECK(blind(spots[index]) == (index % 2 == 1));
    }
}

TEST_CASE("a plan varied is off by less than the next coarse one, the same for the same draw", "[plans]") {
    const Plan plan{.steps = {select(Weapon::GRENADE), face(1), hold(Key::RIGHT, 100), aim(AIM_LEVEL),
                              tap(DIGIT_KEYS[3]), hold(Key::SPACE, 12), point({.x = 300, .y = 200})},
                    .words = "a shot"};
    bool other_aim = false;
    bool other_power = false;
    bool other_walk = false;
    for (std::uint32_t draw = 1; draw < 500; ++draw) {
        const Plan off = varied(plan, draw);
        REQUIRE(off.steps.size() == plan.steps.size());
        CHECK(off.words == "a shot, varied");
        CHECK(off.steps[0].weapon == Weapon::GRENADE);
        CHECK(off.steps[1].a == 1);
        CHECK((off.steps[2].a >= 75 && off.steps[2].a <= 125));
        CHECK(std::abs(off.steps[3].a - AIM_LEVEL) <= 7 * AIM_DEGREE);
        CHECK(off.steps[4].key == DIGIT_KEYS[3]);
        CHECK((off.steps[5].a >= 8 && off.steps[5].a <= 16));
        CHECK(off.steps[6].a == 300);
        other_walk = other_walk || off.steps[2].a != 100;
        other_aim = other_aim || off.steps[3].a != AIM_LEVEL;
        other_power = other_power || off.steps[5].a != 12;
        CHECK(varied(plan, draw).steps[3].a == off.steps[3].a);
    }

    CHECK(other_aim);
    CHECK(other_power);
    CHECK(other_walk);
    // The fire key is held a frame at the least.
    CHECK(varied({.steps = {hold(Key::SPACE, 1)}, .words = ""}, 0).steps[0].a == 1);
}

TEST_CASE("a crate within reach is gone for: walks its way, with a jump or none, and the Teleport onto it", "[plans]") {
    const testing::BotMatch match;
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    CHECK(crate_plans(*state, match.turn).empty());
    const wh::sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place at = place_of(*worm);
    const std::int32_t way = at.x < state->landscape.mask.width / 2 ? 1 : -1;
    const auto add_crate = [&state](Place place) {
        wh::sim::Crate crate{};
        crate.entity.block.x = wh::math::Fixed::from_int(place.x);
        crate.entity.block.y = wh::math::Fixed::from_int(place.y);
        crate.block.contents.kind = wh::sim::CrateKind::WEAPON;
        crate.block.contents.weapon = Weapon::BANANA_BOMB;
        static_cast<void>(state->objects.add(state->objects.root(), crate));
    };

    // One out of reach: nothing to go for.
    add_crate({.x = at.x + (way * (CRATE_REACH + 100)), .y = at.y});
    CHECK(crate_plans(*state, match.turn).empty());

    add_crate({.x = at.x + (way * 150), .y = at.y});
    const std::vector<Plan> plans = crate_plans(*state, match.turn);
    const bool teleports = can_choose(*state, match.turn.team, Weapon::TELEPORT);
    REQUIRE(plans.size() == (MOVE_WALKS.size() * 2) + (teleports ? 1 : 0));
    const Key arrow = way < 0 ? Key::LEFT : Key::RIGHT;
    for (const Plan& plan : plans) {
        INFO(plan.words);
        if (plan.steps.front().what == Do::SELECT) {
            CHECK(plan.steps.front().weapon == Weapon::TELEPORT);
            CHECK(plan.steps[2].a == at.x + (way * 150));
        } else {
            CHECK(plan.steps.front().what == Do::HOLD);
            CHECK(plan.steps.front().key == arrow);
            CHECK(plan.words.contains("crate"));
        }
    }

    CHECK(crate_plans(*state, {.team = match.turn.team, .worm = 99}).empty());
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
