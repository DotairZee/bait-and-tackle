// SPDX-License-Identifier: GPL-3.0-or-later
// How the computer judges a shot: the picture its shots are traced
// against, the trace, the damage a blast would do, and a throw's arc.
#include <computer/shot_picture.hh>
#include <computer/throws.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

using namespace wh::sim;
using wh::sim::testing::empty_mask;
using wh::sim::testing::fill;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t PIXEL = 0x10000;

// A map 64 pixels square with a pixel of land at (5, 5), team 1's worm at
// (20, 20) colliding with the landscape and the standing worms, and team
// 2's at (30, 30).
struct Picture {
    TestWorld world{{1, 1}};
    ObjectId me;

    Picture() : me(world.worm_id(1, 1)) {
        world.state.setup.map_width = 64;
        world.state.setup.map_height = 64;
        world.solid(5, 5, 6, 6);
        world.place_worm(1, 1, 20, 20, layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::STANDING_WORMS));
        world.place_worm(2, 1, 30, 30);
    }

    [[nodiscard]] CollisionMask take() const { return shot_picture(world.state, me); }
};

// Blasts among team 1's worm 1 (the computer's) at (100, 500) and team 2's
// at (300, 500), each its own alliance; the water is far below.
struct Blast {
    TestWorld world{{1, 1}};
    ComputerBlock block{};
    ObjectId me;

    Blast() : me(world.worm_id(1, 1)) {
        world.place_worm(1, 1, 100, 500);
        world.place_worm(2, 1, 300, 500);
        block.team = 1;
        block.skill = 40;
        block.worm_answer[0] = 1;
        block.worm_answer[1] = 1;
    }

    [[nodiscard]] PlanDamage at(std::int32_t x, std::int32_t y, bool skip_own = false) const {
        return blast_damage(world.state, block, me, skip_own, x * PIXEL, y * PIXEL, 50, 30);
    }

    WormRecord& enemy() { return world.state.data.teams.teams[1].worms[0]; }
};

// Throws in a map 100 pixels square with a floor from y 40, from (50, 10)
// straight down to (50, 40) in 10 frames, with nothing pulling.
struct Throw {
    TestWorld world{{1, 1}};
    ComputerBlock block{};
    ObjectId me;
    ThrowAim aim{.from_x = 50 * PIXEL,
                 .from_y = 10 * PIXEL,
                 .at_x = 50 * PIXEL,
                 .at_y = 40 * PIXEL,
                 .pull_x = 0,
                 .pull_y = 0,
                 .frames = 10,
                 .radius = 50,
                 .damage = 30,
                 .lands_anywhere = false};

    Throw() : me(world.worm_id(1, 1)) {
        world.state.setup.map_width = 100;
        world.state.setup.map_height = 100;
        world.state.landscape.mask = empty_mask(100, 100);
        world.solid(0, 40, 100, 100);
        world.place_worm(1, 1, 0, 0);
        world.place_worm(2, 1, 50, 38);
        block.team = 1;
        block.worm_answer[0] = 1;
        block.worm_answer[1] = 1;
    }

    [[nodiscard]] std::optional<ComputerPlan> plan() const {
        const CollisionMask picture = shot_picture(world.state, me);
        return plan_throw(world.state, block, me, picture, Weapon::GRENADE, aim);
    }
};

}  // namespace

TEST_CASE("the shot picture is the landscape with the other entities its worm collides with", "[computer]") {
    Picture picture;
    const CollisionMask taken = picture.take();
    CHECK(taken.width == 64);
    CHECK(taken.height == 64);
    CHECK(taken.stride == 8);
    CHECK(picture_solid(taken, 5, 5));
    CHECK(picture_solid(taken, 30, 30));
    CHECK_FALSE(picture_solid(taken, 20, 20));
    CHECK_FALSE(picture_solid(taken, 6, 5));
    CHECK_FALSE(picture_solid(taken, -1, 5));
    CHECK_FALSE(picture_solid(taken, 5, -1));
    CHECK_FALSE(picture_solid(taken, 64, 5));
    CHECK_FALSE(picture_solid(taken, 5, 64));

    // Not without the landscape's layer.
    picture.world.entity(picture.me).collides_with = layer_bit(Layer::STANDING_WORMS);
    CHECK_FALSE(picture_solid(picture.take(), 5, 5));
}

TEST_CASE("the shot picture draws each shape at its position less its hot spot, clipped", "[computer]") {
    Picture picture;
    TestWorld& world = picture.world;
    // A shape two pixels wide with only its right one solid, its hot spot
    // a pixel in.
    CollisionShape shape{.hot_x = 1, .hot_y = 0, .mask = empty_mask(2, 1)};
    fill(shape.mask, 1, 0, 2, 1);
    world.state.setup.shapes[5] = shape;
    world.place_worm(2, 1, 40, 40).shape = 5;
    // Others: not targetable, a layer it does not collide with, shapes
    // that are not there, outside the map, and an emptied slot.
    world.add_stone(10, 10, 0, Layer::STANDING_WORMS);
    world.entity(world.add_stone(11, 11, 0, Layer::STANDING_WORMS)).targetable = 0;
    world.add_stone(12, 12, 0, Layer::GRAVESTONES);
    world.entity(world.add_stone(13, 13, 0, Layer::STANDING_WORMS)).shape = 41;
    world.entity(world.add_stone(14, 14, 0, Layer::STANDING_WORMS)).shape = 99;
    world.add_stone(-3, 70, 0, Layer::STANDING_WORMS);
    world.add_stone(-1, 20, 0, Layer::STANDING_WORMS);
    world.add_stone(64, 21, 0, Layer::STANDING_WORMS);
    world.add_stone(22, -1, 0, Layer::STANDING_WORMS);
    const ObjectId gone = world.add_stone(15, 15, 0, Layer::STANDING_WORMS);
    static_cast<void>(world.state.world.layers[std::to_underlying(Layer::STANDING_WORMS)].empty_slot(gone));

    const CollisionMask taken = picture.take();
    CHECK(picture_solid(taken, 40, 40));
    CHECK_FALSE(picture_solid(taken, 39, 40));
    CHECK_FALSE(picture_solid(taken, 41, 40));
    CHECK(picture_solid(taken, 10, 10));
    CHECK_FALSE(picture_solid(taken, 11, 11));
    CHECK_FALSE(picture_solid(taken, 12, 12));
    CHECK_FALSE(picture_solid(taken, 13, 13));
    CHECK_FALSE(picture_solid(taken, 14, 14));
    CHECK_FALSE(picture_solid(taken, 15, 15));
}

TEST_CASE("a trace finds land at a point every 6 pixels, around it but never right of it", "[computer]") {
    Picture picture;
    picture.world.place_worm(2, 1, 0, 0);
    // From (0, 10) to (30, 10): points at 0, 5, ..., 30.
    picture.world.solid(20, 10, 21, 11);
    std::int32_t x = 0;
    std::int32_t y = 10 * PIXEL;
    CHECK(trace_hits(picture.take(), x, y, 30 * PIXEL, 10 * PIXEL));
    CHECK(x == 20 * PIXEL);
    CHECK(y == 10 * PIXEL);

    // A pixel at 19 is 4 right of the point at 15, and missed.
    Picture missed;
    missed.world.place_worm(2, 1, 0, 0);
    missed.world.solid(19, 10, 20, 11);
    x = 0;
    y = 10 * PIXEL;
    CHECK_FALSE(trace_hits(missed.take(), x, y, 30 * PIXEL, 10 * PIXEL));
    CHECK(x == 30 * PIXEL);
    CHECK(y == 10 * PIXEL);

    // A step of 2^31 has no points: nothing moves.
    x = 0;
    y = 0;
    CHECK_FALSE(trace_hits(missed.take(), x, y, std::numeric_limits<std::int32_t>::min(), 0));
    CHECK(x == 0);
}

TEST_CASE("a blast hurts the worms within its radius, less the farther they are", "[computer]") {
    Blast blast;
    CHECK(blast.at(300, 500).enemy == 30);
    CHECK(blast.at(300, 500).own == 0);
    CHECK(blast.at(275, 500).enemy == 15);
    CHECK(blast.at(240, 500).enemy == 0);
    CHECK(blast.at(250, 500).enemy == 0);
    CHECK(blast_damage(blast.world.state, blast.block, blast.me, false, 300 * PIXEL, 500 * PIXEL, 0, 30).enemy == 0);

    // Its own worm is its own side's, thrice, weighed by its skill:
    // (40 + 30) * 90 / 130.
    CHECK(blast.at(100, 500).own == 48);
    CHECK(blast.at(100, 500, true).own == 0);

    // Damage of 10 or less is kept whatever the health.
    CHECK(blast_damage(blast.world.state, blast.block, blast.me, false, 300 * PIXEL, 500 * PIXEL, 50, 10).enemy == 10);
    blast.enemy().health = 5;
    CHECK(blast.at(300, 500).enemy == 5);

    // Damage is held to the health; doubled when damage is doubled.
    blast.enemy().health = 20;
    CHECK(blast.at(300, 500).enemy == 20);
    blast.enemy().health = 100;
    blast.world.state.data.frame.movement_speed = 2;
    CHECK(blast.at(300, 500).enemy == 60);
    blast.world.state.data.frame.movement_speed = 1;

    // Three times the health wraps past the top: the worm's starting health.
    blast.enemy().health = 0x40000000;
    blast.enemy().starting_health = 77;
    CHECK(blast.at(300, 500).enemy == 77);
}

TEST_CASE("a blast counts more by the water, for revenge and for a team after a player's", "[computer]") {
    Blast blast;
    // At the water's surface, twice; 50 pixels from it, half again.
    blast.world.place_worm(2, 1, 300, 900);
    CHECK(blast.at(300, 900).enemy == 60);
    blast.world.place_worm(2, 1, 300, 850);
    CHECK(blast.at(300, 850).enemy == 45);
    blast.world.place_worm(2, 1, 300, 500);

    blast.block.revenge_team = 2;
    blast.block.revenge_worm = 1;
    CHECK(blast.at(300, 500).enemy == 90);
    blast.block.revenge_worm = 2;
    CHECK(blast.at(300, 500).enemy == 60);
    blast.block.revenge_team = 0;

    // WA.exe reads the player of the record after the team's.
    blast.world.state.settings.roster[2].player = 0;
    CHECK(blast.at(300, 500).enemy == 60);

    // After the sixth team there is no record: always doubled.
    TestWorld six({1, 1, 1, 1, 1, 1});
    six.place_worm(1, 1, 100, 500);
    six.place_worm(6, 1, 300, 500);
    for (std::uint32_t team = 2; team <= 5; ++team) {
        six.place_worm(team, 1, 1000, 500);
    }

    CHECK(blast_damage(six.state, blast.block, six.worm_id(1, 1), false, 300 * PIXEL, 500 * PIXEL, 50, 30).enemy == 60);
}

TEST_CASE("a blast counts eliminated teams as nothing, and spared or distant enemies as its own", "[computer]") {
    Blast blast;
    blast.world.state.data.teams.teams[1].eliminated = 1;
    CHECK(blast.at(300, 500).enemy == 0);
    CHECK(blast.at(300, 500).own == 0);
    blast.world.state.data.teams.teams[1].eliminated = 0;

    // Fivefold, weighed: (40 + 30) * 150 / 130.
    blast.world.state.settings.roster[1].spared = 1;
    CHECK(blast.at(300, 500).own == 80);
    CHECK(blast.at(300, 500).enemy == 0);
    blast.world.state.settings.roster[1].spared = 0;

    // The enemy is 200 pixels from its worm.
    blast.world.state.settings.roster[0].action_radius[0] = 199;
    CHECK(blast.at(300, 500).own == 80);
    blast.world.state.settings.roster[0].action_radius[0] = 200;
    CHECK(blast.at(300, 500).enemy == 30);

    // An ally is its own side's.
    blast.world.set_alliance(2, 0);
    CHECK(blast.at(300, 500).own == 48);
}

TEST_CASE("a blast passes over what is not a standing worm", "[computer]") {
    Blast blast;
    blast.world.add_stone(300, 500, 0, Layer::STANDING_WORMS);
    blast.world.entity(blast.world.worm_id(2, 1)).layer = Layer::GRAVESTONES;
    CHECK(blast.at(300, 500).enemy == 0);

    // With no entity at all, nothing is weighed.
    for (const ObjectId id : std::vector<ObjectId>(blast.world.state.world.entities.slots().begin(),
                                                   blast.world.state.world.entities.slots().end())) {
        static_cast<void>(blast.world.state.world.entities.empty_slot(id));
    }

    CHECK(blast.at(300, 500).own == 0);
}

TEST_CASE("a throw is planned with the launch the keys can make, flown frame by frame", "[computer]") {
    Throw thrown;
    const std::optional<ComputerPlan> plan = thrown.plan();
    REQUIRE(plan.has_value());
    const ComputerPlan& p = plan.value();
    // 3 pixels a frame, power 9 steps of 0x369, straight down: 7857 * 24 a
    // frame. Its tenth frame ends at y 38.77, 4 pixels above the floor.
    CHECK(p[PLAN_KIND] == static_cast<std::int32_t>(PlanKind::THROWN));
    CHECK(p[PLAN_WEAPON] == 6);
    CHECK(p[PLAN_POWER] == 9 * 0x369);
    CHECK(p[PLAN_ANGLE] == 0);
    CHECK(p[PLAN_FACING] == -1);
    CHECK(p[THROW_SPEED_X] == 0);
    CHECK(p[THROW_SPEED_Y] == 9 * 0x369 * 24);
    CHECK(p[THROW_STEPS] == 10);
    CHECK(p[THROW_FLOWN] == 10);
    CHECK(p[THROW_FROM_X] == 50 * PIXEL);
    CHECK(p[THROW_FROM_Y] == 10 * PIXEL);
    CHECK(p[THROW_AT_Y] == 40 * PIXEL);
    CHECK(p[THROW_HIT_X] == 50 * PIXEL);
    CHECK(p[THROW_HIT_Y] == 38 * PIXEL);
    CHECK(p[THROW_DRIFT] == 0);
    CHECK(p[THROW_SPOT] == -1);
    CHECK(p[PLAN_SIZE] == 50);
    CHECK(p[THROW_DAMAGE] == 30);
    // The enemy at the landing.
    CHECK(p[PLAN_ENEMY_DAMAGE] == 30);
    CHECK(p[PLAN_OWN_DAMAGE] == 0);
}

TEST_CASE("no throw is planned too weak, against the roof or a closed border, or landing nowhere", "[computer]") {
    Throw weak;
    weak.aim.frames = 100;
    CHECK_FALSE(weak.plan().has_value());

    // Frames counted back: the power would do, but nothing flies.
    Throw backward;
    backward.aim.frames = -10;
    CHECK_FALSE(backward.plan().has_value());

    Throw roof;
    roof.world.state.setup.has_border = true;
    roof.aim.from_y = 5 * PIXEL;
    CHECK_FALSE(roof.plan().has_value());

    for (const std::int32_t from_x : {5, 95}) {
        Throw border;
        border.world.state.settings.roof_without_border = true;
        border.aim.from_x = from_x * PIXEL;
        border.aim.at_x = from_x * PIXEL;
        CHECK_FALSE(border.plan().has_value());
    }

    Throw bottom;
    bottom.world.state.settings.roof_without_border = true;
    bottom.world.state.setup.map_height = 45;
    CHECK_FALSE(bottom.plan().has_value());

    // Over open ground it flies all its frames, and a throw that may land
    // anywhere still counts.
    Throw open;
    open.world.state.landscape.mask = empty_mask(100, 100);
    CHECK_FALSE(open.plan().has_value());
    open.aim.lands_anywhere = true;
    const std::optional<ComputerPlan> flown = open.plan();
    REQUIRE(flown.has_value());
    CHECK(flown.value()[THROW_FLOWN] == 11);

    // The map's border with the throw below its roof.
    Throw bordered;
    bordered.world.state.setup.has_border = true;
    CHECK(bordered.plan().has_value());

    // A closed border that the throw stays inside.
    Throw inside;
    inside.world.state.settings.roof_without_border = true;
    CHECK(inside.plan().has_value());
}

namespace {

// Blows on a shelf 120 pixels long at y 40, a wall at its left end and the
// water at y 90: a worm pushed right goes nearer the water. Team 1's worm
// (the computer's) at (40, 38), team 2's at (50, 38).
struct Push {
    TestWorld world{{1, 1}};
    ComputerBlock block{};
    ObjectId me;

    Push() : me(world.worm_id(1, 1)) {
        world.state.setup.map_width = 200;
        world.state.setup.map_height = 100;
        world.state.landscape.mask = empty_mask(200, 100);
        world.solid(0, 40, 120, 100);
        world.solid(0, 0, 20, 100);
        world.state.data.frame.water_level = 90;
        world.place_worm(1, 1, 40, 38);
        world.place_worm(2, 1, 50, 38);
        block.team = 1;
        block.skill = 40;
        block.worm_answer[0] = 1;
        block.worm_answer[1] = 1;
    }

    // A blow of 30 from the worm facing right, or left.
    [[nodiscard]] PlanDamage right() const {
        return push_damage(world.state, block, me, 40 * PIXEL, 38 * PIXEL, PushBox{.left = 0, .top = -30, .right = 20},
                           30, 1);
    }

    [[nodiscard]] PlanDamage left() const {
        return push_damage(world.state, block, me, 40 * PIXEL, 38 * PIXEL, PushBox{.left = -20, .top = -30, .right = 0},
                           30, -1);
    }

    void enemy_at(std::int32_t x, std::int32_t y) { world.place_worm(2, 1, x, y); }
};

}  // namespace

TEST_CASE("a blow hurts the worms in its box, twice those it pushes toward more water", "[computer]") {
    Push push;
    CHECK(push.right().enemy == 60);
    CHECK(push.right().own == 0);
    CHECK(push.left().enemy == 0);

    // Pushed left, toward the wall.
    push.enemy_at(30, 38);
    CHECK(push.left().enemy == 30);
    CHECK(push.right().enemy == 0);

    // The box's edges: 20 pixels to the side, 30 up, 15 down.
    push.enemy_at(60, 38);
    CHECK(push.right().enemy != 0);
    push.enemy_at(61, 38);
    CHECK(push.right().enemy == 0);
    push.enemy_at(50, 8);
    CHECK(push.right().enemy != 0);
    push.enemy_at(50, 7);
    CHECK(push.right().enemy == 0);
    push.enemy_at(50, 53);
    CHECK(push.right().enemy != 0);
    push.enemy_at(50, 54);
    CHECK(push.right().enemy == 0);

    // Its own worm, in the box, is never counted.
    push.enemy_at(150, 38);
    CHECK(push.right().own == 0);
}

TEST_CASE("a blow counts its own side's thrice or fivefold, and more for revenge and a player's team", "[computer]") {
    Push push;
    // An ally: 3 * 60, weighed by skill: (40 + 30) * 180 / 130.
    push.world.set_alliance(2, 0);
    CHECK(push.right().own == 96);
    CHECK(push.right().enemy == 0);
    push.world.set_alliance(2, 1);

    // Spared, or farther than its worm's action radius: 5 * 60, weighed.
    push.world.state.settings.roster[1].spared = 1;
    CHECK(push.right().own == 161);
    push.world.state.settings.roster[1].spared = 0;
    push.world.state.settings.roster[0].action_radius[0] = 9;
    CHECK(push.right().own == 161);
    push.world.state.settings.roster[0].action_radius[0] = 10;
    CHECK(push.right().enemy == 60);

    push.block.revenge_team = 2;
    push.block.revenge_worm = 1;
    CHECK(push.right().enemy == 180);
    push.block.revenge_worm = 2;
    CHECK(push.right().enemy == 120);
    push.block.revenge_team = 0;

    push.world.state.settings.roster[2].player = 0;
    CHECK(push.right().enemy == 120);
}

TEST_CASE("a blow passes over what is not a standing worm, and weighs nothing with no entity", "[computer]") {
    Push push;
    push.world.add_stone(50, 30, 0, Layer::STANDING_WORMS);
    push.world.entity(push.world.worm_id(2, 1)).layer = Layer::GRAVESTONES;
    CHECK(push.right().enemy == 0);

    for (const ObjectId id : std::vector<ObjectId>(push.world.state.world.entities.slots().begin(),
                                                   push.world.state.world.entities.slots().end())) {
        static_cast<void>(push.world.state.world.entities.empty_slot(id));
    }

    CHECK(push.right().own == 0);
}
