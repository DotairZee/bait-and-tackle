// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's shot search: the weapon lists it tries, the weapons drawn
// from them, each weapon's search, and the throw search that plans the
// thrown and launched weapons.
#include <computer/plans.hh>
#include <computer/shot_picture.hh>
#include <computer/shot_search.hh>
#include <computer/thinking.hh>
#include <computer/throws.hh>
#include <match/draws.hh>
#include <setup/weapon_defaults.hh>
#include <teams/team_records.hh>
#include <weapons/weapon_settings.hh>

#include <wh/math/angle.hh>
#include <wh/sim/state/worm_state.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

using namespace wh::sim;
using wh::math::Fixed;
using wh::sim::testing::empty_mask;
using wh::sim::testing::fill;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t PIXEL = 0x10000;
constexpr std::uint32_t WORM_SHAPE = 3;
constexpr std::uint32_t MULTIPLIER = 0x19660D;
constexpr std::uint32_t INCREMENT = 0x3C6EF35F;

// The computer's generator after `steps` steps from `seed`.
std::uint32_t stepped(std::uint32_t seed, std::int32_t steps) {
    for (std::int32_t step = 0; step < steps; ++step) {
        seed = seed * MULTIPLIER + INCREMENT;
    }

    return seed;
}

// A flat range 300 pixels wide with its floor at y 100: team 1's worm (the
// computer's) at x 50, team 2's at x 250, both standing 10 pixels up, the
// built-in weapons with the guns reaching across it, and team 1 with five
// Grenades.
struct Range {
    TestWorld world;
    Computer computer;
    ObjectId me;

    Range(std::initializer_list<int> worms = {1, 1}) : world(worms), me(world.worm_id(1, 1)) {
        world.state.setup.map_width = 300;
        world.state.setup.map_height = 200;
        world.state.landscape.mask = empty_mask(300, 200);
        world.solid(0, 100, 300, 200);
        world.state.world.water.gravity = PIXEL / 8;
        // The worms' shape, for the game's own: a 10-pixel square about
        // the worm.
        CollisionShape worm_shape{.hot_x = 5, .hot_y = 5, .mask = empty_mask(10, 10)};
        fill(worm_shape.mask, 0, 0, 10, 10);
        world.state.setup.shapes[WORM_SHAPE] = worm_shape;
        stand(1, 1, 50, 90, layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::STANDING_WORMS));
        stand(2, 1, 250, 90);
        team_record(world.state, 1).active_worm = 1;
        setup::weapon_defaults::fill_defaults(world.state.setup.weapons, {.gun_range = 300});
        ammo(Weapon::GRENADE, 5);
        ComputerBlock& block = computer.block;
        block.team = 1;
        block.skill = 40;
        block.worms_alive = 1;
        block.worm_answer[0] = 1;
        block.worm_answer[1] = 1;
        block.team_answer[3] = 1;  // the team may choose its weapon
    }

    // Places a worm, standing, with the worms' shape.
    EntityBlock& stand(std::uint32_t team, std::uint32_t slot, std::int32_t x, std::int32_t y,
                       std::uint32_t collides_with = layer_bit(Layer::LANDSCAPE)) {
        EntityBlock& block = world.place_worm(team, slot, x, y, collides_with);
        block.shape = WORM_SHAPE;
        return block;
    }

    void ammo(Weapon weapon, std::int32_t count) {
        inventory_of(world.state, 1).counts[wh::ids::weapon_index(weapon)] = count;
    }

    WeaponDef& weapon(Weapon kind) { return weapon_def(world.state.setup, kind); }

    void spot(std::int16_t x, std::int16_t y) {
        ComputerBlock& block = computer.block;
        block.spots.at(static_cast<std::size_t>(block.spot_count)) = ComputerSpot{.x = x, .y = y, .walk = 0};
        ++block.spot_count;
    }

    // Runs the frame to its end: the frames it paused for.
    template <typename Frame>
    std::int32_t run(Frame frame) {
        computer.run.stack.frames.emplace_back(frame);
        std::int32_t pauses = 0;
        bool paused = true;

        while (paused) {
            world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(computer, delivery); });
            pauses += paused ? 1 : 0;
        }

        return pauses;
    }

    std::int32_t search_throw(Weapon weapon) {
        computer.run.picture = shot_picture(world.state, me);
        return run(throw_search(world.state, computer, weapon, PlanInto::CANDIDATE));
    }

    [[nodiscard]] std::int32_t found() const { return computer.run.stack.returned; }

    // What the throw search should find from the spots at the enemy at
    // (x, y), for a weapon that does not break up, worked out throw by
    // throw: each spot's times in turn, a plan kept when it is the first or
    // the best is not at least as good.
    [[nodiscard]] std::optional<ComputerPlan> expected_throw(Weapon kind, std::int32_t x, std::int32_t y) {
        const ThrowSearchFrame times = throw_search(world.state, computer, kind, PlanInto::CANDIDATE);
        const ShotConfig& shot = weapon_settings<LaunchSettings>(weapon(kind)).shots.first_shot;
        const Fixed pull_y =
            Fixed::from_raw((shot.gravity_percent * PIXEL) / 100) * Fixed::from_raw(world.state.world.water.gravity);
        EntityBlock& worm = world.entity(me);
        const Fixed home_x = worm.x;
        const Fixed home_y = worm.y;
        const CollisionMask picture = shot_picture(world.state, me);
        std::optional<ComputerPlan> best;
        for (std::int32_t index = 0; index < computer.block.spot_count; ++index) {
            const ComputerSpot& spot = computer.block.spots.at(static_cast<std::size_t>(index));
            worm.x = Fixed::from_int(spot.x);
            worm.y = Fixed::from_int(spot.y);
            for (std::int32_t time = times.first_time; time <= times.last_time; time += times.time_step) {
                const ThrowAim aim{.from_x = spot.x * PIXEL,
                                   .from_y = spot.y * PIXEL,
                                   .at_x = x * PIXEL,
                                   .at_y = (y + 8) * PIXEL,
                                   .pull_x = 0,
                                   .pull_y = pull_y.raw(),
                                   .frames = (time * 50) >> 16,
                                   .radius = shot.explosion_size * 2 + 16,
                                   .damage = shot.explosion_size,
                                   .lands_anywhere = times.fused != 0};
                std::optional<ComputerPlan> plan = plan_throw(world.state, computer.block, me, picture, kind, aim);
                if (!plan.has_value() || !throw_kept(times, weapon(kind), plan.value(), time, spot.x, spot.y)) {
                    continue;
                }

                if (!best.has_value() ||
                    !plan_at_least_as_good(world.state, computer.block, plan.value(), best.value())) {
                    plan.value()[THROW_SPOT] = index;
                    best = plan;
                }
            }
        }

        worm.x = home_x;
        worm.y = home_y;
        return best;
    }
};

ComputerPlan hit_plan(std::int32_t enemy, std::int32_t own) {
    ComputerPlan plan{};
    plan[PLAN_KIND] = static_cast<std::int32_t>(PlanKind::THROWN);
    plan[PLAN_ENEMY_DAMAGE] = enemy;
    plan[PLAN_OWN_DAMAGE] = own;
    return plan;
}

}  // namespace

TEST_CASE("a list's weapons are those its team can use, weighed by count and preference", "[computer]") {
    Range range;
    range.weapon(Weapon::BAZOOKA).computer_weight = 10;
    range.weapon(Weapon::GRENADE).computer_weight = 7;
    range.weapon(Weapon::SHOTGUN).computer_weight = 3;
    range.weapon(Weapon::UZI).computer_weight = 0;
    range.weapon(Weapon::MINE).computer_weight = -2;
    range.ammo(Weapon::BAZOOKA, 3);
    range.ammo(Weapon::GRENADE, -1);
    range.ammo(Weapon::SHOTGUN, 25);
    range.ammo(Weapon::UZI, 1);
    range.ammo(Weapon::MINE, 1);
    const std::array list{Weapon::DYNAMITE, Weapon::BAZOOKA, Weapon::UZI,
                          Weapon::GRENADE,  Weapon::MINE,    Weapon::SHOTGUN};
    std::vector<WeaponDraw> draws{{.weapon = 99, .weight = 1}};
    gather_weapons(draws, range.world.state, 1, list);
    CHECK(draws == std::vector<WeaponDraw>{
                       {.weapon = 1, .weight = 40}, {.weapon = 6, .weight = 147}, {.weapon = 11, .weight = 63}});
}

TEST_CASE("a weapon is drawn by its share of the weights, and weights too high may draw none", "[computer]") {
    CHECK_FALSE(draw_weapon({}, 0).has_value());
    const std::vector<WeaponDraw> draws{{.weapon = 1, .weight = 1}, {.weapon = 6, .weight = 3}};
    CHECK(draw_weapon(draws, 0x3FFF) == 1);
    CHECK(draw_weapon(draws, 0x4000) == 6);
    CHECK(draw_weapon(draws, 0x1233FFFF) == 6);
    CHECK(draw_weapon(draws, 0x12340000) == 1);

    // 0x10000 times 0x10000 wraps to 0, and 0x18000 times it to the most
    // negative.
    CHECK_FALSE(draw_weapon({{.weapon = 1, .weight = 0x10000}, {.weapon = 6, .weight = 0x8000}}, 0).has_value());
}

TEST_CASE("a plan's harm to its own side is cut by skill and level, and too much gives the plan up", "[computer]") {
    ComputerBlock block{};
    block.skill = 30;  // a whole of 130
    block.level = 65;
    block.worms_alive = 8;  // the enemies' harm over 2
    ComputerPlan plan = hit_plan(30, 26);
    CHECK(own_harm_allowed(block, plan));
    CHECK(plan[PLAN_OWN_DAMAGE] == 13);

    plan = hit_plan(30, 0);
    CHECK(own_harm_allowed(block, plan));

    block.level = 0;
    plan = hit_plan(30, 26);
    CHECK_FALSE(own_harm_allowed(block, plan));
    CHECK(plan[PLAN_OWN_DAMAGE] == 26);
    CHECK(plan[PLAN_KIND] == 0);

    // With one worm left, the enemies' harm over 7.
    block.worms_alive = 1;
    plan = hit_plan(70, 9);
    CHECK(own_harm_allowed(block, plan));
    plan = hit_plan(70, 10);
    CHECK_FALSE(own_harm_allowed(block, plan));
}

TEST_CASE("a throw search times a fused weapon by its fuse, others by their flight or their own fuse", "[computer]") {
    Range range;
    range.computer.run.candidate[PLAN_KIND] = 3;
    range.computer.block.plan[PLAN_KIND] = 3;
    const ThrowSearchFrame fused = throw_search(range.world.state, range.computer, Weapon::GRENADE, PlanInto::PLAN);
    CHECK(range.computer.block.plan[PLAN_KIND] == 0);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 3);
    CHECK(fused.weapon == 6);
    CHECK(fused.into == PlanInto::PLAN);
    CHECK(fused.first_time == 0x10000);
    CHECK(fused.last_time == 0x50000);
    CHECK(fused.time_step == 0x10000);
    CHECK(fused.fused == 1);

    // A fuse of its own, and a shot that explodes on the landscape.
    WeaponDef& grenade = range.weapon(Weapon::GRENADE);
    change_weapon_settings<LaunchSettings>(grenade, [](LaunchSettings& settings) {
        settings.shots.first_shot.fuse_ms = 2500;
        settings.shots.first_shot.hits = layer_bit(Layer::LANDSCAPE);
    });
    const ThrowSearchFrame flying =
        throw_search(range.world.state, range.computer, Weapon::GRENADE, PlanInto::CANDIDATE);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 0);
    CHECK(flying.first_time == 0x1999);
    CHECK(flying.last_time == 0x30000);
    CHECK(flying.time_step == 0x6666);
    CHECK(flying.fused == 0);

    change_weapon_settings<LaunchSettings>(grenade,
                                           [](LaunchSettings& settings) { settings.shots.first_shot.hits = 0; });
    const ThrowSearchFrame own = throw_search(range.world.state, range.computer, Weapon::GRENADE, PlanInto::CANDIDATE);
    CHECK(own.first_time == 0x28000);
    CHECK(own.last_time == 0x28000);
    CHECK(own.time_step == 0x10000);
    CHECK(own.fused == 1);
}

TEST_CASE("a throw is kept near its fuse, near its aim unless it may miss, and fire only where it spreads",
          "[computer]") {
    WeaponDef weapon{};
    ThrowSearchFrame frame{};
    ComputerPlan plan{};
    plan[THROW_FLOWN] = 50;
    plan[THROW_AT_X] = 100 * PIXEL;
    plan[THROW_AT_Y] = 100 * PIXEL;
    plan[THROW_HIT_X] = 100 * PIXEL;
    plan[THROW_HIT_Y] = 100 * PIXEL;

    // Unfused, the time is not looked at.
    CHECK(throw_kept(frame, weapon, plan, 0x50000, 0, 0));
    frame.fused = 1;
    CHECK(throw_kept(frame, weapon, plan, 0x10000 + 0x4CCC, 0, 0));
    CHECK(throw_kept(frame, weapon, plan, 0x10000 - 0x4CCC, 0, 0));
    CHECK_FALSE(throw_kept(frame, weapon, plan, 0x10000 + 0x4CCD, 0, 0));

    // 32 pixels off in all is near enough.
    plan[THROW_HIT_X] = 120 * PIXEL;
    plan[THROW_HIT_Y] = 112 * PIXEL;
    CHECK(throw_kept(frame, weapon, plan, 0x10000, 0, 0));
    plan[THROW_HIT_Y] = 112 * PIXEL + 1;
    CHECK_FALSE(throw_kept(frame, weapon, plan, 0x10000, 0, 0));
    weapon.computer_may_miss = 1;
    CHECK(throw_kept(frame, weapon, plan, 0x10000, 0, 0));

    // Fire from the spot at (100, 110): landing 10 above it, it must be at
    // least that far to the side; and no more than 8 below its aim.
    frame.fire = 1;
    plan[THROW_HIT_X] = 110 * PIXEL;
    plan[THROW_HIT_Y] = 100 * PIXEL;
    CHECK(throw_kept(frame, weapon, plan, 0x10000, 100, 110));
    plan[THROW_HIT_X] = 109 * PIXEL;
    CHECK_FALSE(throw_kept(frame, weapon, plan, 0x10000, 100, 110));
    plan[THROW_HIT_Y] = 108 * PIXEL;
    CHECK(throw_kept(frame, weapon, plan, 0x10000, 100, 90));
    plan[THROW_HIT_Y] = 109 * PIXEL;
    CHECK_FALSE(throw_kept(frame, weapon, plan, 0x10000, 100, 90));
}

TEST_CASE("a throw search tries the spots at the enemy, pausing before every other, and puts the worm back",
          "[computer]") {
    Range range;
    range.spot(40, 90);
    range.spot(45, 90);
    range.spot(60, 90);
    range.world.entity(range.me).resting = 3;
    const std::optional<ComputerPlan> expected = range.expected_throw(Weapon::GRENADE, 250, 90);
    REQUIRE(expected.has_value());
    range.computer.block.random = 7;

    CHECK(range.search_throw(Weapon::GRENADE) == 2);
    CHECK(range.found() == 1);
    CHECK(range.computer.run.candidate == expected.value());
    CHECK(range.computer.run.candidate[PLAN_WEAPON] == 6);
    // One draw for the enemy: a start of 0, the only one with 3 spots.
    CHECK(range.computer.block.random == stepped(7, 1));
    const EntityBlock& worm = range.world.entity(range.me);
    CHECK(worm.x == Fixed::from_int(50));
    CHECK(worm.y == Fixed::from_int(90));
    CHECK(worm.resting == 0);
    CHECK(worm.collides_with == (layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::STANDING_WORMS)));
}

TEST_CASE("a throw search draws a start for each enemy worm and passes over everything else", "[computer]") {
    Range range({2, 1, 1});
    // Team 1's other worm, a stone among the standing worms, an emptied
    // slot, and team 3's worm moving: none is aimed at.
    range.stand(1, 2, 150, 90);
    range.world.add_stone(150, 50, 0, Layer::STANDING_WORMS);
    const ObjectId gone = range.world.add_stone(150, 40, 0, Layer::STANDING_WORMS);
    static_cast<void>(range.world.state.world.entities.empty_slot(gone));
    range.stand(3, 1, 200, 90);
    range.world.entity(range.world.worm_id(3, 1)).layer = Layer::MOVING_WORMS;
    for (std::int16_t index = 0; index < 25; ++index) {
        range.spot(static_cast<std::int16_t>(20 + index), 90);
    }

    // 25 spots: every second one, from the draw's start of 0 or 1.
    range.computer.block.random = 7;
    const std::int32_t start = static_cast<std::int32_t>((stepped(7, 1) >> 16) % 2);
    const std::int32_t tried = (25 - start + 1) / 2;
    CHECK(range.search_throw(Weapon::GRENADE) == (tried + 1) / 2);
    CHECK(range.computer.block.random == stepped(7, 1));

    // With team 3's worm standing, two draws, and the pauses run on.
    range.world.entity(range.world.worm_id(3, 1)).layer = Layer::STANDING_WORMS;
    range.computer.block.random = 7;
    const std::int32_t second_start = static_cast<std::int32_t>((stepped(7, 2) >> 16) % 2);
    const std::int32_t both = tried + (25 - second_start + 1) / 2;
    CHECK(range.search_throw(Weapon::GRENADE) == (both + 1) / 2);
    CHECK(range.computer.block.random == stepped(7, 2));
}

TEST_CASE("a throw search finds nothing without spots, without the weapon, or without an enemy", "[computer]") {
    Range range;
    range.computer.block.random = 7;
    CHECK(range.search_throw(Weapon::GRENADE) == 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.random == 7);

    range.spot(40, 90);
    range.ammo(Weapon::GRENADE, 0);
    CHECK(range.search_throw(Weapon::GRENADE) == 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.random == 7);

    range.ammo(Weapon::GRENADE, 5);
    range.world.entity(range.world.worm_id(2, 1)).layer = Layer::MOVING_WORMS;
    CHECK(range.search_throw(Weapon::GRENADE) == 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.random == 7);
}

TEST_CASE("a spot the worm does not fit is passed over, and a worm that does not fit back stays", "[computer]") {
    Range range;
    range.spot(40, 100);  // in the floor
    CHECK(range.search_throw(Weapon::GRENADE) == 1);
    CHECK(range.found() == 0);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(50));

    // Where the worm stood is filled in: it stays at the spot.
    range.computer.block.spots[0].y = 90;
    range.world.solid(50, 90, 51, 91);
    CHECK(range.search_throw(Weapon::GRENADE) == 1);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(40));
}

TEST_CASE("a weapon that breaks up is aimed above its enemy, its pieces' damage counted", "[computer]") {
    Range range;
    range.ammo(Weapon::CLUSTER_BOMB, 5);
    range.spot(40, 90);
    range.spot(45, 90);
    CHECK(range.search_throw(Weapon::CLUSTER_BOMB) == 1);
    REQUIRE(range.found() == 1);
    const LaunchSettings settings = weapon_settings<LaunchSettings>(range.weapon(Weapon::CLUSTER_BOMB));
    const std::int32_t size = settings.shots.first_shot.explosion_size;
    const ComputerPlan& plan = range.computer.run.candidate;
    CHECK(plan[PLAN_SIZE] == (size * 2 + 16) * 2);
    CHECK(plan[THROW_DAMAGE] == size + settings.shots.second_shot.explosion_size * settings.shots.fragments[2]);
    CHECK(plan[THROW_AT_Y] == 50 * PIXEL);

    // The other kind of pieces counts the same.
    change_weapon_settings<LaunchSettings>(range.weapon(Weapon::CLUSTER_BOMB), [](LaunchSettings& changed) {
        changed.shots.fragments[0] = static_cast<std::int32_t>(Fragments::UNKNOWN_3);
    });
    CHECK(range.search_throw(Weapon::CLUSTER_BOMB) == 1);
    CHECK(range.computer.run.candidate[PLAN_SIZE] == (size * 2 + 16) * 2);

    // Fire is marked; the wind pulls.
    range.ammo(Weapon::PETROL_BOMB, 5);
    range.world.state.world.water.wind = PIXEL / 100;
    CHECK(range.search_throw(Weapon::PETROL_BOMB) == 1);
}

TEST_CASE("a weapon's search plans the thrown weapons, and weighs the plan's harm to its own side", "[computer]") {
    Range range({2, 1});
    range.spot(40, 90);
    range.spot(45, 90);
    range.run(WeaponSearchFrame{.weapon = 6});
    CHECK(range.found() == 1);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 3);

    // A gun is planned by the line search.
    range.ammo(Weapon::SHOTGUN, 1);
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    range.run(WeaponSearchFrame{.weapon = 11});
    CHECK(range.found() == 1);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 2);

    // Its other worm beside the enemy, and a fuse of 3 seconds, so that
    // every throw found hurts both: too much harm to its own side.
    range.stand(1, 2, 252, 90);
    change_weapon_settings<LaunchSettings>(range.weapon(Weapon::GRENADE),
                                           [](LaunchSettings& settings) { settings.shots.first_shot.fuse_ms = 3000; });
    range.run(WeaponSearchFrame{.weapon = 6});
    CHECK(range.found() == 0);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 0);

    // Nothing found.
    range.ammo(Weapon::GRENADE, 0);
    range.run(WeaponSearchFrame{.weapon = 6, .into = PlanInto::PLAN});
    CHECK(range.found() == 0);

    // The Fire Punch is planned by the close-combat search.
    range.ammo(Weapon::FIRE_PUNCH, 1);
    range.stand(2, 1, 52, 90);
    range.computer.block.spots[0].x = 30;
    range.run(WeaponSearchFrame{.weapon = 16});
    CHECK(range.computer.run.candidate[PLAN_KIND] == 5);

    // A weapon no search plans finds nothing.
    range.run(WeaponSearchFrame{.weapon = 40});
    CHECK(range.found() == 0);
    CHECK(range.world.state.unported.parts.empty());
}

TEST_CASE("a list draws up to four weapons; the first that plans is weighed against the plan", "[computer]") {
    Range range;
    range.spot(40, 90);
    range.spot(45, 90);
    ComputerBlock& block = range.computer.block;
    block.game_answer[8] = 1;  // the turn's worm
    block.random = 7;
    range.run(WeaponListFrame{.list = 2, .random = 0x1234});
    CHECK(block.plan[PLAN_KIND] == 3);
    CHECK(block.plan[PLAN_RANDOM] == 0x1234);
    CHECK(block.plan[PLAN_WORM] == 1);
    // A draw for the list, one for the enemy.
    CHECK(block.random == stepped(7, 2));

    // A plan no better than the one it has is not kept.
    block.plan[PLAN_ENEMY_DAMAGE] = 1000;
    block.plan[PLAN_RANDOM] = 0;
    range.run(WeaponListFrame{.list = 2, .random = 0x1234});
    CHECK(block.plan[PLAN_RANDOM] == 0);

    // With no enemy standing, weapons that find nothing: four drawn, each
    // taken off the list.
    range.world.entity(range.world.worm_id(2, 1)).layer = Layer::MOVING_WORMS;
    range.ammo(Weapon::GRENADE, 0);
    for (const Weapon weapon : {Weapon::UZI, Weapon::SHOTGUN, Weapon::HANDGUN, Weapon::MINIGUN, Weapon::FIRE_PUNCH}) {
        range.ammo(weapon, 1);
    }

    block.random = 7;
    range.run(WeaponListFrame{.list = 7});
    CHECK(block.random == stepped(7, 4));
    CHECK(range.computer.run.choices.size() == 1);

    // An empty list draws once.
    block.random = 7;
    range.run(WeaponListFrame{.list = 6});
    CHECK(block.random == stepped(7, 1));
}

TEST_CASE("the worm's own weapon is its list alone, and one past the table is not looked up", "[computer]") {
    Range range;
    range.spot(40, 90);
    range.run(WeaponListFrame{.list = 0, .forced = 6});
    CHECK(range.computer.block.plan[PLAN_WEAPON] == 6);

    range.computer.block.random = 7;
    range.run(WeaponListFrame{.list = 0, .forced = 71});
    CHECK(range.computer.block.random == 7);
    CHECK(range.world.state.unported.parts.size() == 1);
    range.run(WeaponListFrame{.list = 0, .forced = -1});
    CHECK(range.computer.block.random == 7);
}

TEST_CASE("the search waits for the weapon choice, and searches a weapon already taken into the plan", "[computer]") {
    Range range;
    range.spot(40, 90);
    ComputerBlock& block = range.computer.block;
    block.team_answer[3] = 0;
    block.random = 7;
    range.run(ShotSearchFrame{});
    CHECK(block.random == 7);
    CHECK(block.plan == ComputerPlan{});

    block.team_answer[3] = 1;
    block.team_answer[4] = 6;  // the Grenade
    block.team_answer[5] = 1;
    block.game_answer[8] = 1;
    range.run(ShotSearchFrame{});
    CHECK(block.plan[PLAN_WEAPON] == 6);
    CHECK(block.plan[PLAN_RANDOM] == 7);
    CHECK(block.plan[PLAN_WORM] == 1);
    CHECK(range.computer.run.picture == CollisionMask{});

    // A weapon taken that finds nothing leaves the plan's words.
    block.plan = ComputerPlan{};
    block.team_answer[4] = 40;
    range.run(ShotSearchFrame{});
    CHECK(block.plan == ComputerPlan{});
}

TEST_CASE("the search tries the worm's own weapon alone", "[computer]") {
    Range range;
    range.spot(40, 90);
    ComputerBlock& block = range.computer.block;
    block.worm_answer[15] = 6;
    block.random = 7;
    range.run(ShotSearchFrame{});
    CHECK(block.plan[PLAN_WEAPON] == 6);
    CHECK(block.random == stepped(7, 2));
}

TEST_CASE("the search tries its lists in WA.exe's order, stepping the match's generator twice", "[computer]") {
    Range range;
    range.ammo(Weapon::GRENADE, 0);
    // Walls at both ends: no water to walk into either way.
    range.world.solid(0, 0, 5, 100);
    range.world.solid(295, 0, 300, 100);
    ComputerBlock& block = range.computer.block;
    MatchState& match = range.world.state;

    // With no plan, every list once: the order's draw and one for each.
    for (const std::uint32_t seed : {0U, 2U}) {
        block.random = seed;
        range.run(ShotSearchFrame{});
        CHECK(block.random == stepped(seed, 8));
    }

    // A clean hit already, with no water near: the Fire Punch is passed over
    // with a draw from the match's generator, and the Air Strike with one of
    // its own; then no more.
    const std::uint32_t match_random = match.data.random.match_random;
    block.plan = hit_plan(10, 0);
    block.random = 7;
    range.run(ShotSearchFrame{});
    CHECK(block.random == stepped(7, 6));
    CHECK(match.data.random.match_random != match_random);

    // A plan that hurts its own side is no clean hit: every list again.
    block.plan = hit_plan(10, 5);
    block.random = 7;
    range.run(ShotSearchFrame{});
    CHECK(block.random == stepped(7, 8));
    block.plan = hit_plan(10, 0);

    // In sudden death the Air Strike is tried all the same.
    block.game_answer[3] = 1;
    block.random = 7;
    range.run(ShotSearchFrame{});
    CHECK(block.random == stepped(7, 7));
    block.game_answer[3] = 0;

    // In the water the Fire Punch is tried.
    match.data.frame.water_level = 50;
    block.random = 7;
    range.run(ShotSearchFrame{});
    CHECK(block.random == stepped(7, 7));
    match.data.frame.water_level = 900;

    // A plan that hurts no enemy: the match's generator steps once, at the
    // end, and every weapon is tried.
    block.plan = hit_plan(0, 0);
    block.random = 7;
    MatchState copy = match;
    range.run(ShotSearchFrame{});
    CHECK(block.random == stepped(7, 8));
    static_cast<void>(draw_match_random(copy));
    CHECK(match.data.random.match_random == copy.data.random.match_random);
}

namespace {

// The unit vector of an angle as the worm's aim turns it: half the angle,
// turned a half turn more when facing left.
void check_unit(wh::math::Fixed x, wh::math::Fixed y, std::uint16_t half) {
    CHECK(x == wh::math::sine(wh::math::Angle{half}));
    CHECK(y == wh::math::cosine(wh::math::Angle{half}));
}

// A shot from (from_x, from_y) at (to_x, to_y), whole pixels, with the
// Shotgun's blast.
LineShot shot_at(std::int32_t from_x, std::int32_t from_y, std::int32_t to_x, std::int32_t to_y) {
    return {.from_x = from_x * PIXEL,
            .from_y = from_y * PIXEL,
            .to_x = to_x * PIXEL,
            .to_y = to_y * PIXEL,
            .radius = 58,
            .damage = 25};
}

}  // namespace

TEST_CASE("a gun is aimed along its line in the worm's steps, facing the way it goes", "[computer]") {
    Range range;
    const MatchState& match = range.world.state;
    Fixed x = Fixed::from_int(10);
    Fixed y = Fixed::from_int(0);
    CHECK(aim_along(match, x, y) == LineAim{.angle = 0x8000, .facing = 1});
    check_unit(x, y, 0x4000);

    x = Fixed::from_int(-10);
    y = Fixed::from_int(0);
    CHECK(aim_along(match, x, y) == LineAim{.angle = 0x8000, .facing = -1});
    check_unit(x, y, 0xC000);

    x = Fixed::from_int(0);
    y = Fixed::from_int(-10);
    CHECK(aim_along(match, x, y) == LineAim{.angle = 0x10000, .facing = 1});
    check_unit(x, y, 0x8000);

    // Straight down faces left with the aim at 0: a whole turn, as none.
    x = Fixed::from_int(0);
    y = Fixed::from_int(10);
    CHECK(aim_along(match, x, y) == LineAim{.angle = 0, .facing = -1});
    check_unit(x, y, 0);

    // A little below level rounds down to the step below.
    x = Fixed::from_int(210);
    y = Fixed::from_int(4);
    CHECK(aim_along(match, x, y) == LineAim{.angle = 0x7E00, .facing = 1});
    check_unit(x, y, 0x3F00);
}

TEST_CASE("a gun's shot goes along its aim until something is within 3 pixels of it", "[computer]") {
    Range range;
    MatchState& match = range.world.state;
    const ComputerBlock& block = range.computer.block;
    const CollisionMask picture = shot_picture(match, range.me);

    // One step below level, the shot falls about a pixel in 40; the pixels
    // 3 to its right meet the enemy's square at x 245, from x 242.
    const std::optional<ComputerPlan> plan =
        plan_line(match, block, range.me, picture, Weapon::SHOTGUN, shot_at(40, 90, 250, 94));
    REQUIRE(plan.has_value());
    const ComputerPlan& words = plan.value();
    CHECK(words[PLAN_WEAPON] == 11);
    CHECK(words[PLAN_WEAPON_DEF] == 11);
    CHECK(words[PLAN_KIND] == 2);
    CHECK(words[PLAN_SIZE] == 58);
    CHECK(words[LINE_DAMAGE] == 25);
    CHECK(words[LINE_LENGTH] == 202 * PIXEL);
    CHECK(words[LINE_FROM_X] == 40 * PIXEL);
    CHECK(words[LINE_FROM_Y] == 90 * PIXEL);
    CHECK(words[LINE_AT_X] == 250 * PIXEL);
    CHECK(words[LINE_AT_Y] == 94 * PIXEL);
    CHECK(words[LINE_HIT_X] == 242 * PIXEL);
    CHECK(words[LINE_HIT_Y] == 94 * PIXEL);
    CHECK(words[LINE_ANGLE] == 0x7E00);
    CHECK(words[LINE_FACING] == 1);
    CHECK(words[LINE_SPOT] == -1);
    const PlanDamage hurt = blast_damage(match, block, range.me, false, 242 * PIXEL, 94 * PIXEL, 58, 25);
    CHECK(hurt.enemy > 0);
    CHECK(words[PLAN_ENEMY_DAMAGE] == hurt.enemy);
    CHECK(words[PLAN_OWN_DAMAGE] == hurt.own);
}

TEST_CASE("a gun's shot that runs out of range stops a pixel past its last", "[computer]") {
    Range range;
    MatchState& match = range.world.state;
    change_weapon_settings<GunSettings>(range.weapon(Weapon::SHOTGUN), [](GunSettings& gun) { gun.range = 100; });
    const CollisionMask picture = shot_picture(match, range.me);
    const std::optional<ComputerPlan> plan =
        plan_line(match, range.computer.block, range.me, picture, Weapon::SHOTGUN, shot_at(40, 90, 250, 94));
    REQUIRE(plan.has_value());
    CHECK(plan.value()[LINE_LENGTH] == 101 * PIXEL);
    // The table's unit vector, made whole again, is a little longer than
    // 1: 100 pixels takes it past x 140.
    CHECK(plan.value()[LINE_HIT_X] == 140 * PIXEL);
    CHECK(plan.value()[LINE_HIT_Y] == 92 * PIXEL);
    CHECK(plan.value()[PLAN_ENEMY_DAMAGE] == 0);

    // A gun with no range shoots nothing.
    change_weapon_settings<GunSettings>(range.weapon(Weapon::SHOTGUN), [](GunSettings& gun) { gun.range = 0; });
    CHECK_FALSE(plan_line(match, range.computer.block, range.me, picture, Weapon::SHOTGUN, shot_at(40, 90, 250, 94))
                    .has_value());
}

TEST_CASE("a gun's shot that leaves the map, or is stopped where it starts, plans nothing", "[computer]") {
    Range range;
    MatchState& match = range.world.state;
    const CollisionMask picture = shot_picture(match, range.me);
    const auto plans = [&](const LineShot& shot) {
        return plan_line(match, range.computer.block, range.me, picture, Weapon::SHOTGUN, shot).has_value();
    };

    CHECK_FALSE(plans(shot_at(40, 70, 250, 70)));  // over the enemy, out to the right
    CHECK_FALSE(plans(shot_at(40, 90, 0, 90)));    // out to the left
    CHECK_FALSE(plans(shot_at(40, 90, 40, 0)));    // out of the top
    CHECK(plans(shot_at(40, 90, 40, 150)));        // into the floor
    CHECK_FALSE(plans(shot_at(40, 98, 250, 98)));  // the floor 3 pixels below the start
}

TEST_CASE("a line search pauses for each enemy, tries every spot, and keeps the best", "[computer]") {
    Range range({1, 1, 1});
    range.stand(3, 1, 280, 90);
    range.spot(40, 90);
    range.spot(60, 90);
    range.spot(45, 90);
    range.world.entity(range.me).resting = 3;
    MatchState& match = range.world.state;
    range.computer.run.picture = shot_picture(match, range.me);
    range.computer.run.candidate[PLAN_KIND] = 5;
    range.computer.block.random = 7;

    // What each spot plans, the worm standing there.
    std::array<ComputerPlan, 3> plans{};
    EntityBlock& worm = range.world.entity(range.me);
    for (std::size_t index = 0; index < plans.size(); ++index) {
        const ComputerSpot& spot = range.computer.block.spots.at(index);
        worm.x = Fixed::from_int(spot.x);
        const std::optional<ComputerPlan> plan =
            plan_line(match, range.computer.block, range.me, range.computer.run.picture, Weapon::SHOTGUN,
                      shot_at(spot.x, spot.y, 250, 94));
        REQUIRE(plan.has_value());
        plans.at(index) = plan.value();
        plans.at(index)[LINE_SPOT] = static_cast<std::int32_t>(index);
    }

    worm.x = Fixed::from_int(50);
    worm.resting = 3;
    // The nearer spot is the better; the third is no better than it.
    REQUIRE_FALSE(plan_at_least_as_good(match, range.computer.block, plans[1], plans[0]));
    REQUIRE(plan_at_least_as_good(match, range.computer.block, plans[2], plans[1]));

    range.ammo(Weapon::SHOTGUN, 1);
    const LineSearchFrame frame = line_search(range.computer, Weapon::SHOTGUN, PlanInto::CANDIDATE);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 0);
    CHECK(range.run(frame) == 2);
    CHECK(range.found() == 1);
    CHECK(range.computer.block.random == 7);
    // Team 3's worm, behind team 2's, is shot at from the spots too; the
    // best is the shot at team 2's from the nearest.
    CHECK(range.computer.run.candidate == plans[1]);
    CHECK(worm.x == Fixed::from_int(50));
    CHECK(worm.y == Fixed::from_int(90));
    CHECK(worm.resting == 0);
}

TEST_CASE("a line search finds nothing without spots, the gun, a shot, or an enemy", "[computer]") {
    Range range;
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    const auto search = [&] { return range.run(line_search(range.computer, Weapon::SHOTGUN, PlanInto::PLAN)); };
    CHECK(search() == 0);
    CHECK(range.found() == 0);

    range.spot(40, 100);  // in the floor
    range.ammo(Weapon::SHOTGUN, 0);
    CHECK(search() == 0);
    CHECK(range.found() == 0);

    range.ammo(Weapon::SHOTGUN, 1);
    CHECK(search() == 1);
    CHECK(range.found() == 0);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(50));

    // A spot it fits, with the shot leaving the map: the worm goes back.
    range.computer.block.spots[0] = ComputerSpot{.x = 40, .y = 90, .walk = 0};
    change_weapon_settings<GunSettings>(range.weapon(Weapon::SHOTGUN), [](GunSettings& gun) { gun.range = 0; });
    CHECK(search() == 1);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.plan[PLAN_KIND] == 0);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(50));

    range.world.entity(range.world.worm_id(2, 1)).layer = Layer::MOVING_WORMS;
    CHECK(search() == 0);
}

TEST_CASE("a line search leaves its worm at the last spot when where it stood is filled", "[computer]") {
    Range range;
    range.ammo(Weapon::SHOTGUN, 1);
    range.spot(40, 90);
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    range.world.solid(50, 90, 51, 91);
    CHECK(range.run(line_search(range.computer, Weapon::SHOTGUN, PlanInto::CANDIDATE)) == 1);
    CHECK(range.found() == 1);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(40));
}

TEST_CASE("a blow's plan is the box it reaches beside the worm and the damage there", "[computer]") {
    Range range;
    range.stand(2, 1, 60, 90);
    const MatchState& match = range.world.state;
    const ComputerBlock& block = range.computer.block;
    const ComputerPlan right =
        close_plan(match, block, range.me, Weapon::FIRE_PUNCH, 50 * PIXEL, 90 * PIXEL, -162, 30, 1);
    CHECK(right[PLAN_WEAPON] == 16);
    CHECK(right[PLAN_WEAPON_DEF] == 16);
    CHECK(right[PLAN_KIND] == 5);
    CHECK(right[CLOSE_LEFT] == 0);
    CHECK(right[CLOSE_TOP] == -162);
    CHECK(right[CLOSE_RIGHT] == 20);
    CHECK(right[CLOSE_BOTTOM] == 15);
    CHECK(right[CLOSE_X] == 50 * PIXEL);
    CHECK(right[CLOSE_Y] == 90 * PIXEL);
    CHECK(right[CLOSE_FACING_WAY] == 1);
    CHECK(right[CLOSE_SPOT] == -1);
    const PlanDamage hurt = push_damage(match, block, range.me, 50 * PIXEL, 90 * PIXEL,
                                        PushBox{.left = 0, .top = -162, .right = 20}, 30, 1);
    CHECK(hurt.enemy > 0);
    CHECK(right[PLAN_ENEMY_DAMAGE] == hurt.enemy);
    CHECK(right[PLAN_OWN_DAMAGE] == hurt.own);

    const ComputerPlan left =
        close_plan(match, block, range.me, Weapon::FIRE_PUNCH, 50 * PIXEL, 90 * PIXEL, -162, 30, -1);
    CHECK(left[CLOSE_LEFT] == -20);
    CHECK(left[CLOSE_RIGHT] == 0);
    CHECK(left[CLOSE_FACING_WAY] == -1);
    CHECK(left[PLAN_ENEMY_DAMAGE] == 0);
}

TEST_CASE("a close-combat search tries every spot facing each way, once for each enemy", "[computer]") {
    Range range({1, 1, 1});
    range.stand(2, 1, 60, 90);
    range.stand(3, 1, 280, 90);
    range.spot(50, 90);
    range.spot(70, 90);
    range.spot(150, 90);
    range.ammo(Weapon::FIRE_PUNCH, 1);
    range.world.entity(range.me).resting = 3;
    MatchState& match = range.world.state;
    const ComputerBlock& block = range.computer.block;

    // The two blows that reach team 2's worm; the rise of 147 pixels puts
    // the box's top 162 up.
    const ComputerPlan from_left =
        close_plan(match, block, range.me, Weapon::FIRE_PUNCH, 50 * PIXEL, 90 * PIXEL, -162, 30, 1);
    const ComputerPlan from_right =
        close_plan(match, block, range.me, Weapon::FIRE_PUNCH, 70 * PIXEL, 90 * PIXEL, -162, 30, -1);
    REQUIRE(from_left[PLAN_ENEMY_DAMAGE] != 0);
    REQUIRE(from_right[PLAN_ENEMY_DAMAGE] != 0);
    ComputerPlan best = from_left;
    best[CLOSE_SPOT] = 0;
    if (!plan_at_least_as_good(match, block, from_right, best)) {
        best = from_right;
        best[CLOSE_SPOT] = 1;
    }

    range.computer.run.candidate[PLAN_KIND] = 3;
    const CloseSearchFrame frame = close_search(range.computer, Weapon::FIRE_PUNCH, PlanInto::CANDIDATE);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 0);
    CHECK(range.run(frame) == 2);
    CHECK(range.found() == 1);
    CHECK(range.computer.run.candidate == best);
    const EntityBlock& worm = range.world.entity(range.me);
    CHECK(worm.x == Fixed::from_int(50));
    CHECK(worm.resting == 0);
}

TEST_CASE("a close-combat search plans the Fire Punch alone, with spots, the weapon and gravity", "[computer]") {
    Range range;
    range.stand(2, 1, 60, 90);
    range.ammo(Weapon::FIRE_PUNCH, 1);
    range.ammo(Weapon::PROD, 1);
    const auto search = [&](Weapon weapon) { return range.run(close_search(range.computer, weapon, PlanInto::PLAN)); };

    CHECK(search(Weapon::FIRE_PUNCH) == 0);  // no spots
    CHECK(range.found() == 0);

    range.spot(50, 90);
    CHECK(search(Weapon::PROD) == 0);
    CHECK(range.found() == 0);

    range.ammo(Weapon::FIRE_PUNCH, 0);
    CHECK(search(Weapon::FIRE_PUNCH) == 0);
    CHECK(range.found() == 0);
    range.ammo(Weapon::FIRE_PUNCH, 1);

    // With no gravity WA.exe's punch rises for ever.
    range.world.state.world.water.gravity = 0;
    CHECK(search(Weapon::FIRE_PUNCH) == 0);
    CHECK(range.world.state.unported.parts.size() == 1);

    // A punch that does not rise reaches 15 pixels up, gravity or none.
    change_weapon_settings<FirePunchSettings>(range.weapon(Weapon::FIRE_PUNCH),
                                              [](FirePunchSettings& punch) { punch.rise = 0; });
    CHECK(search(Weapon::FIRE_PUNCH) == 1);
    CHECK(range.found() == 1);
    CHECK(range.computer.block.plan[CLOSE_TOP] == -15);
    CHECK(range.world.state.unported.parts.size() == 1);

    // A spot it does not fit, and no enemy.
    range.computer.block.spots[0].y = 100;
    CHECK(search(Weapon::FIRE_PUNCH) == 1);
    CHECK(range.found() == 0);
    range.world.entity(range.world.worm_id(2, 1)).layer = Layer::MOVING_WORMS;
    CHECK(search(Weapon::FIRE_PUNCH) == 0);
}

TEST_CASE("a close-combat search leaves its worm at the last spot when where it stood is filled", "[computer]") {
    Range range;
    range.stand(2, 1, 60, 90);
    range.ammo(Weapon::FIRE_PUNCH, 1);
    range.spot(40, 90);
    range.world.solid(50, 90, 51, 91);
    CHECK(range.run(close_search(range.computer, Weapon::FIRE_PUNCH, PlanInto::CANDIDATE)) == 1);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(40));
}

namespace {

// The range with its worms standing on the floor, as the path search
// needs them: one pixel each, team 1's (the computer's) idle at (50, 99),
// team 2's at (60, 99); and Dynamite.
void stand_on_floor(Range& range) {
    range.world.place_worm(1, 1, 50, 99, layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::STANDING_WORMS)).state =
        static_cast<std::int32_t>(WormState::IDLE);
    range.world.place_worm(2, 1, 60, 99);
    range.ammo(Weapon::DYNAMITE, 1);
}

PlacedAim placed_at(std::int32_t from_x, std::int32_t from_y, std::int32_t at_x, std::int32_t at_y) {
    return {.from_x = from_x * PIXEL,
            .from_y = from_y * PIXEL,
            .at_x = at_x * PIXEL,
            .at_y = at_y * PIXEL,
            .size = 166,
            .damage = 75};
}

}  // namespace

TEST_CASE("a placed weapon is planned at a spot within reach of the enemy, facing it", "[computer]") {
    Range range;
    stand_on_floor(range);
    const MatchState& match = range.world.state;
    const ComputerBlock& block = range.computer.block;
    const std::optional<ComputerPlan> plan =
        placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(45, 99, 60, 99));
    REQUIRE(plan.has_value());
    const ComputerPlan& words = plan.value();
    CHECK(words[PLAN_WEAPON] == 21);
    CHECK(words[PLAN_WEAPON_DEF] == 21);
    CHECK(words[PLAN_KIND] == 1);
    CHECK(words[PLAN_SIZE] == 166);
    CHECK(words[PLACED_DAMAGE] == 75);
    CHECK(words[PLACED_AT_X] == 45 * PIXEL);
    CHECK(words[PLACED_AT_Y] == 99 * PIXEL);
    CHECK(words[PLACED_FROM_X] == 45 * PIXEL);
    CHECK(words[PLACED_FROM_Y] == 99 * PIXEL);
    CHECK(words[PLACED_FACING] == 1);
    CHECK(words[PLACED_SPOT] == -1);
    CHECK(words[PLACED_ROUTE] == -1);
    // Its own worm, 5 pixels off, is left out.
    const PlanDamage hurt = blast_damage(match, block, range.me, true, 45 * PIXEL, 99 * PIXEL, 166, 75);
    CHECK(hurt.enemy > 0);
    CHECK(words[PLAN_ENEMY_DAMAGE] == hurt.enemy);
    CHECK(words[PLAN_OWN_DAMAGE] == 0);

    // Level with the enemy it faces left.
    CHECK(placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(60, 99, 60, 99)).value()[PLACED_FACING] ==
          -1);

    // At most 8 pixels below the enemy, and 20 from it across and up.
    CHECK(placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(60, 107, 60, 99)).has_value());
    CHECK_FALSE(placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(60, 108, 60, 99)).has_value());
    CHECK(placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(50, 89, 60, 99)).has_value());
    CHECK_FALSE(placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(50, 88, 60, 99)).has_value());
}

TEST_CASE("a placed search sets the weapon down by the enemy and runs as far as the route goes", "[computer]") {
    Range range;
    stand_on_floor(range);
    range.spot(45, 99);
    range.spot(70, 99);
    range.spot(150, 99);  // out of reach
    range.spot(45, 99);   // as good as the first, which it does not replace
    MatchState& match = range.world.state;
    ComputerBlock& block = range.computer.block;
    block.random = 7;

    // What each spot in reach plans, and which is the better.
    ComputerPlan best = placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(45, 99, 60, 99)).value();
    best[PLACED_SPOT] = 0;
    const ComputerPlan other = placed_plan(match, block, range.me, Weapon::DYNAMITE, placed_at(70, 99, 60, 99)).value();
    if (!plan_at_least_as_good(match, block, other, best)) {
        best = other;
        best[PLACED_SPOT] = 1;
    }

    range.computer.run.candidate[PLAN_KIND] = 3;
    const PlacedSearchFrame frame = placed_search(range.computer, Weapon::DYNAMITE, PlanInto::CANDIDATE);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 0);
    // The route search pauses; the spots' search does not.
    CHECK(range.run(frame) > 0);
    CHECK(range.found() == 1);
    CHECK(block.random == stepped(7, 1));

    // It runs to the place on the route farthest from the blast, and the
    // blast is counted again with it there.
    const ComputerPlan& plan = range.computer.run.candidate;
    REQUIRE(plan[PLACED_ROUTE] >= 0);
    REQUIRE(plan[PLACED_ROUTE] < block.route_count);
    const ComputerSpot& away = block.route.at(static_cast<std::size_t>(plan[PLACED_ROUTE]));
    for (std::int32_t index = 0; index < block.route_count; ++index) {
        const ComputerSpot& place = block.route.at(static_cast<std::size_t>(index));
        CHECK(std::abs(place.x - (best[PLACED_AT_X] >> 16)) <= std::abs(away.x - (best[PLACED_AT_X] >> 16)));
    }

    EntityBlock& worm = range.world.entity(range.me);
    CHECK(worm.x == Fixed::from_int(50));
    worm.x = Fixed::from_int(away.x);
    worm.y = Fixed::from_int(away.y);
    const PlanDamage hurt = blast_damage(match, block, range.me, false, best[PLACED_AT_X], best[PLACED_AT_Y], 166, 75);
    worm.x = Fixed::from_int(50);
    worm.y = Fixed::from_int(99);
    best[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    best[PLAN_OWN_DAMAGE] = hurt.own;
    best[PLACED_ROUTE] = plan[PLACED_ROUTE];
    CHECK(plan == best);

    // The weapon search plans Dynamite with it.
    range.computer.run.candidate[PLAN_KIND] = 0;
    range.run(WeaponSearchFrame{.weapon = 21});
    CHECK(range.computer.run.candidate[PLAN_KIND] == 1);
}

TEST_CASE("a placed weapon's blast is its mine's or its shot's", "[computer]") {
    Range range;
    stand_on_floor(range);
    range.spot(45, 99);
    const auto search = [&](Weapon weapon) {
        range.ammo(weapon, 1);
        return range.run(placed_search(range.computer, weapon, PlanInto::PLAN));
    };

    const std::int32_t strength = weapon_settings<PlacedMineSettings>(range.weapon(Weapon::MINE)).mine.strength;
    CHECK(search(Weapon::MINE) > 0);
    CHECK(range.computer.block.plan[PLAN_SIZE] == (strength * 2) + 16);
    CHECK(range.computer.block.plan[PLACED_DAMAGE] == strength);

    // A dropped weapon whose shot breaks up: doubled, with its pieces.
    for (const Fragments fragments : {Fragments::SECOND_SHOTS, Fragments::UNKNOWN_3}) {
        change_weapon_settings<LaunchSettings>(range.weapon(Weapon::DYNAMITE), [&](LaunchSettings& settings) {
            settings.shots.fragments[fragment::KIND] = static_cast<std::int32_t>(fragments);
            settings.shots.fragments[fragment::COUNT] = 3;
            settings.shots.second_shot.explosion_size = 10;
        });
        CHECK(search(Weapon::DYNAMITE) > 0);
        CHECK(range.computer.block.plan[PLAN_SIZE] == 332);
        CHECK(range.computer.block.plan[PLACED_DAMAGE] == 105);
    }

    // A timed charge is not planned.
    change_weapon_settings<PlacedMineSettings>(range.weapon(Weapon::MINE), [](PlacedMineSettings& settings) {
        settings.mode = static_cast<std::int32_t>(PlacingMode::TIMED_CHARGE);
    });
    CHECK(search(Weapon::MINE) == 0);
    CHECK(range.found() == 0);
}

TEST_CASE("a placed search finds nothing without spots, the weapon, an enemy in reach, or a route", "[computer]") {
    Range range;
    stand_on_floor(range);
    const auto search = [&] { return range.run(placed_search(range.computer, Weapon::DYNAMITE, PlanInto::PLAN)); };
    range.computer.block.random = 7;
    CHECK(search() == 0);
    CHECK(range.found() == 0);

    range.spot(150, 99);
    CHECK(search() == 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.random == stepped(7, 1));

    range.computer.block.spots[0].x = 45;
    range.ammo(Weapon::DYNAMITE, 0);
    CHECK(search() == 0);
    CHECK(range.found() == 0);
    range.ammo(Weapon::DYNAMITE, 1);

    // A worm that is not standing still finds no route.
    range.world.entity(range.me).state = static_cast<std::int32_t>(WormState::FALLING);
    CHECK(search() == 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.plan[PLAN_KIND] == 0);
}

TEST_CASE("a placed search gives up where its worm does not fit, and may leave it there", "[computer]") {
    Range range({2, 1});
    stand_on_floor(range);
    range.spot(45, 99);
    const auto search = [&] { return range.run(placed_search(range.computer, Weapon::DYNAMITE, PlanInto::PLAN)); };

    // Its other worm at the spot.
    range.stand(1, 2, 45, 99);
    CHECK(search() > 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.plan[PLAN_KIND] == 0);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(50));
    range.stand(1, 2, 200, 50);

    // Something in the crates' list at the end of the route, where it would
    // run to: the route search leaves the crates out, the run does not.
    EntityBlock& worm = range.world.entity(range.me);
    worm.collides_with |= layer_bit(Layer::CRATES);
    const ObjectId crate = range.world.add_stone(284, 99, layer_bit(Layer::LANDSCAPE), Layer::CRATES);
    CHECK(search() > 0);
    CHECK(range.found() == 0);
    CHECK(range.computer.block.route[15] ==
          ComputerSpot{.x = 284, .y = 99, .walk = range.computer.block.route[15].walk});
    CHECK(worm.x == Fixed::from_int(50));
    range.world.state.objects.get<Gravestone>(crate).entity.block.targetable = 0;

    // Where it stood filled in: it stays where it ran to.
    range.world.solid(50, 99, 51, 100);
    CHECK(search() > 0);
    CHECK(range.found() == 1);
    CHECK(worm.x == Fixed::from_int(284));
    CHECK(worm.y == Fixed::from_int(99));
}

namespace {

// An Air Strike on team 2's worm from the spot at (from_x, 90): by
// default five drops, each a blast 76 pixels across with 30 damage.
struct StrikeBlast {
    std::int32_t size = 380;
    std::int32_t damage = 150;
};

StrikeAim strike_at(std::int32_t from_x, std::int32_t direction, std::int32_t slope = 0, StrikeBlast blast = {}) {
    return {.from_x = from_x * PIXEL,
            .from_y = 90 * PIXEL,
            .at_x = 250 * PIXEL,
            .at_y = 90 * PIXEL,
            .slope = slope,
            .size = blast.size,
            .damage = blast.damage,
            .direction = direction};
}

// What the strike search should find from the spots, the worm standing at
// each: the run from the left, then from the right, the better kept.
ComputerPlan expected_strike(Range& range, Weapon weapon, StrikeBlast blast = {}) {
    MatchState& match = range.world.state;
    const ComputerBlock& block = range.computer.block;
    std::array<ComputerPlan, 2> runs{};
    std::array<bool, 2> found{};
    for (std::size_t run = 0; run < runs.size(); ++run) {
        for (std::int32_t index = 0; index < block.spot_count; ++index) {
            const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(index));
            EntityBlock& worm = range.world.entity(range.me);
            const Fixed stood_x = worm.x;
            const Fixed stood_y = worm.y;
            worm.x = Fixed::from_int(spot.x);
            worm.y = Fixed::from_int(spot.y);
            const std::optional<ComputerPlan> plan =
                strike_plan(match, block, range.me, range.computer.run.picture, weapon,
                            strike_at(spot.x, run == 0 ? -1 : 1, 0, blast));
            worm.x = stood_x;
            worm.y = stood_y;
            if (plan.has_value() &&
                (!found.at(run) || !plan_at_least_as_good(match, block, plan.value(), runs.at(run)))) {
                runs.at(run) = plan.value();
                runs.at(run)[TARGETED_SPOT] = index;
            }

            found.at(run) = found.at(run) || plan.has_value();
        }
    }

    return !found[1] || plan_at_least_as_good(match, block, runs[1], runs[0]) ? runs[0] : runs[1];
}

}  // namespace

TEST_CASE("a strike's drops fall from above the map to where they first meet the landscape", "[computer]") {
    Range range;
    MatchState& match = range.world.state;
    const ComputerBlock& block = range.computer.block;
    range.computer.run.picture = shot_picture(match, range.me);
    const CollisionMask& picture = range.computer.run.picture;
    const auto plan = [&](Weapon weapon, const StrikeAim& aim) {
        return strike_plan(match, block, range.me, picture, weapon, aim);
    };

    // Without wind the plane flying left starts its row of drops (5 at 32
    // pixels) 80 pixels to the right of the enemy, and 276 more: the 69
    // frames the drops fall to its height, at 4 pixels a frame across. From
    // (606, -208) the line meets the enemy's right side; WA.exe keeps the
    // start as the wind's line would have it, over the enemy.
    ComputerPlan words = plan(Weapon::AIR_STRIKE, strike_at(50, -1)).value();
    ComputerPlan expected{};
    expected[PLAN_WEAPON] = 27;
    expected[PLAN_WEAPON_DEF] = 27;
    expected[PLAN_KIND] = 4;
    expected[PLAN_SIZE] = 380;
    expected[TARGETED_DAMAGE] = 150;
    expected[TARGETED_FROM_X] = 50 * PIXEL;
    expected[TARGETED_FROM_Y] = 90 * PIXEL;
    expected[TARGETED_AT_X] = 250 * PIXEL;
    expected[TARGETED_AT_Y] = 90 * PIXEL;
    expected[TARGETED_HIT_X] = 258 * PIXEL;
    expected[TARGETED_HIT_Y] = 82 * PIXEL;
    expected[TARGETED_RELEASE_X] = 250 * PIXEL;
    expected[TARGETED_AIM_Y] = 90 * PIXEL;
    expected[TARGETED_DIRECTION] = -1;
    expected[TARGETED_SPOT] = -1;
    const PlanDamage hurt = blast_damage(match, block, range.me, false, 258 * PIXEL, 82 * PIXEL, 380, 150);
    CHECK(hurt.enemy > 0);
    expected[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    expected[PLAN_OWN_DAMAGE] = hurt.own;
    CHECK(words == expected);

    // Flying right, from (-106, -208), it meets the enemy's left side.
    words = plan(Weapon::AIR_STRIKE, strike_at(50, 1)).value();
    CHECK(words[TARGETED_HIT_X] == 241 * PIXEL);
    CHECK(words[TARGETED_HIT_Y] == 82 * PIXEL);
    CHECK(words[TARGETED_RELEASE_X] == 250 * PIXEL);
    CHECK(words[TARGETED_DIRECTION] == 1);

    // The Mail Strike's drops feel the wind: half a pixel across for every
    // pixel down starts the line 149 pixels to the left, whichever way the
    // plane flies.
    words = plan(Weapon::POSTAL_STRIKE, strike_at(50, 1, PIXEL / 2)).value();
    CHECK(words[TARGETED_RELEASE_X] == 101 * PIXEL);
    CHECK(words[TARGETED_HIT_X] == 245 * PIXEL);
    CHECK(words[TARGETED_HIT_Y] == 81 * PIXEL);
    CHECK(plan(Weapon::POSTAL_STRIKE, strike_at(50, -1, PIXEL / 2)).value()[TARGETED_HIT_X] == 245 * PIXEL);

    // The line reaches the water first.
    match.data.frame.water_level = 81;
    CHECK_FALSE(plan(Weapon::AIR_STRIKE, strike_at(50, -1)).has_value());
    match.data.frame.water_level = -209;
    CHECK_FALSE(plan(Weapon::AIR_STRIKE, strike_at(50, -1)).has_value());
    CHECK(match.unported.parts.empty());
    match.data.frame.water_level = 900;

    // With no gravity WA.exe never finds how far the drops fall.
    match.world.water.gravity = 0;
    CHECK_FALSE(plan(Weapon::AIR_STRIKE, strike_at(50, -1)).has_value());
    CHECK(match.unported.parts.size() == 1);
    match.unported.parts.clear();
    // An enemy as high as the line starts needs no fall, and the line is
    // level: WA.exe follows it for ever.
    StrikeAim level = strike_at(50, -1);
    level.at_y = -208 * PIXEL;
    CHECK_FALSE(plan(Weapon::AIR_STRIKE, level).has_value());
    CHECK(match.unported.parts.size() == 1);
}

TEST_CASE("a strike search tries the plane both ways and keeps the better run", "[computer]") {
    Range range;
    range.ammo(Weapon::AIR_STRIKE, 1);
    range.spot(50, 90);
    range.spot(60, 90);
    range.spot(40, 90);
    ComputerBlock& block = range.computer.block;
    block.random = 7;
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    const ComputerPlan expected = expected_strike(range, Weapon::AIR_STRIKE);

    range.computer.run.candidate[PLAN_KIND] = 3;
    const StrikeSearchFrame frame = strike_search(range.computer, Weapon::AIR_STRIKE, PlanInto::CANDIDATE);
    CHECK(range.computer.run.candidate[PLAN_KIND] == 0);
    // A pause for the enemy in each run, after its draw.
    CHECK(range.run(frame) == 2);
    CHECK(range.found() == 1);
    CHECK(block.random == stepped(7, 2));
    CHECK(range.computer.run.candidate == expected);
    // The run from the right is no better: the one from the left stays,
    // from the spot farthest from the enemy.
    CHECK(expected[TARGETED_DIRECTION] == -1);
    CHECK(expected[TARGETED_SPOT] == 2);
    CHECK(range.world.entity(range.me).x == Fixed::from_int(50));

    // One small drop from here: a blast 36 pixels across with 10 damage.
    change_strike_settings(range.weapon(Weapon::AIR_STRIKE), [](AirStrikeWeapon& strike) {
        strike.drops = 1;
        ShotSet shots = drop_shots(strike);
        shots.first_shot.explosion_size = 10;
        set_drop_shots(strike, shots);
    });
    const StrikeBlast small{.size = 36, .damage = 10};

    // A wall right of the enemy stops the run from the left far from it;
    // the run from the right is better.
    range.world.solid(280, 0, 300, 90);
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    const ComputerPlan walled = expected_strike(range, Weapon::AIR_STRIKE, small);
    CHECK(walled[TARGETED_DIRECTION] == 1);
    range.run(strike_search(range.computer, Weapon::AIR_STRIKE, PlanInto::PLAN));
    CHECK(range.found() == 1);
    CHECK(block.plan == walled);

    // The enemy out of the picture over a hole: the run from the right
    // falls through it to the water and finds nothing.
    range.world.state.landscape.mask = empty_mask(300, 200);
    range.world.solid(0, 100, 240, 200);
    range.world.solid(280, 0, 300, 90);
    EntityBlock& enemy = range.world.entity(range.world.worm_id(2, 1));
    enemy.x = Fixed::from_int(20);
    enemy.y = Fixed::from_int(30);
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    enemy.x = Fixed::from_int(250);
    enemy.y = Fixed::from_int(90);
    CHECK_FALSE(strike_plan(range.world.state, block, range.me, range.computer.run.picture, Weapon::AIR_STRIKE,
                            strike_at(50, 1, 0, small))
                    .has_value());
    const ComputerPlan holed = expected_strike(range, Weapon::AIR_STRIKE, small);
    CHECK(holed[TARGETED_DIRECTION] == -1);
    CHECK(range.run(strike_search(range.computer, Weapon::AIR_STRIKE, PlanInto::PLAN)) == 2);
    CHECK(range.found() == 1);
    CHECK(block.plan == holed);

    // The weapon search plans the Air Strike with it.
    range.run(WeaponSearchFrame{.weapon = 27});
    CHECK(range.computer.run.candidate[PLAN_KIND] == 4);
}

TEST_CASE("a strike's blast is its drops', and the wind is weighed by the strike", "[computer]") {
    Range range;
    range.spot(50, 90);
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    const auto search = [&](Weapon weapon) {
        range.ammo(weapon, 1);
        range.run(strike_search(range.computer, weapon, PlanInto::PLAN));
        return range.computer.block.plan;
    };

    // Drops that break up: doubled across, their pieces' damage added.
    for (const Fragments fragments : {Fragments::SECOND_SHOTS, Fragments::UNKNOWN_3}) {
        change_strike_settings(range.weapon(Weapon::AIR_STRIKE), [&](AirStrikeWeapon& strike) {
            ShotSet shots = drop_shots(strike);
            shots.fragments[fragment::KIND] = static_cast<std::int32_t>(fragments);
            shots.fragments[fragment::COUNT] = 3;
            shots.second_shot.explosion_size = 10;
            set_drop_shots(strike, shots);
        });
        const ComputerPlan plan = search(Weapon::AIR_STRIKE);
        CHECK(plan[PLAN_SIZE] == 760);
        CHECK(plan[TARGETED_DAMAGE] == 300);
    }

    // The Mail Strike weighs the wind double: a wind of a quarter makes the
    // drops go half a pixel across for every pixel down.
    range.world.state.world.water.wind = PIXEL / 4;
    const ComputerPlan mail = search(Weapon::POSTAL_STRIKE);
    CHECK(mail[TARGETED_RELEASE_X] == 101 * PIXEL);
    CHECK(mail[PLAN_SIZE] == 5 * ((50 * 2) + 16));
}

TEST_CASE("a strike search finds nothing without spots, the weapon, an enemy, or a spot to call it from",
          "[computer]") {
    Range range;
    range.ammo(Weapon::AIR_STRIKE, 1);
    ComputerBlock& block = range.computer.block;
    block.random = 7;
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    const auto search = [&](Weapon weapon) { return range.run(strike_search(range.computer, weapon, PlanInto::PLAN)); };

    // No spots: the run from the right is not tried.
    CHECK(search(Weapon::AIR_STRIKE) == 0);
    CHECK(range.found() == 0);
    range.spot(50, 90);
    range.ammo(Weapon::AIR_STRIKE, 0);
    CHECK(search(Weapon::AIR_STRIKE) == 0);
    CHECK(range.found() == 0);
    CHECK(block.random == 7);
    range.ammo(Weapon::AIR_STRIKE, 1);

    // A spot the worm does not fit at.
    block.spots[0].y = 100;
    CHECK(search(Weapon::AIR_STRIKE) == 1);
    CHECK(range.found() == 0);
    CHECK(block.plan[PLAN_KIND] == 0);
    CHECK(block.random == stepped(7, 1));
    block.spots[0].y = 90;

    // The Concrete Donkey is not called in within 256 pixels across of the
    // enemy.
    range.ammo(Weapon::DONKEY, 1);
    CHECK(search(Weapon::DONKEY) == 1);
    CHECK(range.found() == 0);
    range.stand(2, 1, 280, 90);
    block.spots[0].x = 24;
    range.stand(1, 1, 24, 90, layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::STANDING_WORMS));
    range.computer.run.picture = shot_picture(range.world.state, range.me);
    CHECK(search(Weapon::DONKEY) == 2);
    CHECK(range.found() == 1);
    CHECK(block.plan[PLAN_KIND] == 4);

    // No enemy standing.
    range.world.entity(range.world.worm_id(2, 1)).layer = Layer::MOVING_WORMS;
    CHECK(search(Weapon::DONKEY) == 0);
    CHECK(range.found() == 0);
}
