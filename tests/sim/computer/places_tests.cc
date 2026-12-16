// SPDX-License-Identifier: GPL-3.0-or-later
// How the computer judges places: the danger near them, how soon a walk
// from them falls into the water, the best spot, and the spot by a crate.
#include <computer/places.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using namespace wh::sim;
using wh::math::Fixed;
using wh::sim::testing::empty_mask;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t PIXEL = 0x10000;

// Teams 1 (two worms) and 2 (one), a floor from y 30 down across the 64
// pixels of the landscape, and the water at 40. Team 1's worm 1 is the
// computer's, at (32, 27).
struct Field {
    TestWorld world{{2, 1}};
    ComputerBlock block{};
    ObjectId me;

    Field() : me(world.worm_id(1, 1)) {
        world.solid(0, 30, 64, 64);
        world.state.data.frame.water_level = 40;
        block.team = 1;
        put(me, 32, 27);
        // The other worms far off.
        put(world.worm_id(1, 2), 1000, 27);
        put(world.worm_id(2, 1), 1000, 27);
    }

    void put(ObjectId id, std::int32_t x, std::int32_t y) {
        EntityBlock& entity = world.entity(id);
        entity.x = Fixed::from_int(x);
        entity.y = Fixed::from_int(y);
    }

    ObjectId add_mine(std::int32_t x, std::int32_t y) {
        Mine mine{};
        mine.entity.block.layer = Layer::MINES;
        mine.entity.block.x = Fixed::from_int(x);
        mine.entity.block.y = Fixed::from_int(y);
        const ObjectId id = world.state.objects.add(world.root, std::move(mine));
        world.state.world.entities.append(id);
        return id;
    }

    [[nodiscard]] std::int32_t score_at(std::int32_t x, std::int32_t y, std::int32_t level) const {
        return place_score(world.state, block, me, level * PIXEL, x * PIXEL, y * PIXEL);
    }
};

// Both ways from x 32 the floor ends past x 65 and x -3: the walks fall 15
// pixels into the water at their 34th and 35th steps.
constexpr std::int32_t RIGHT_RISK = ((256 - 33) * 256) + 0x3333;
constexpr std::int32_t LEFT_RISK = ((256 - 34) * 256) + 0x3333;
constexpr std::int32_t FLOOR_RISK = (RIGHT_RISK + LEFT_RISK) / 100;

// 10 pixels off, a thing's nearness is 246.
constexpr std::int32_t NEAR = (0x1000000 - (10 * PIXEL)) >> 16;

}  // namespace

TEST_CASE("a walk from a place falls into the water the sooner, the greater the risk", "[computer]") {
    Field field;
    const MatchState& match = field.world.state;
    // From above the floor the walker first drops to it.
    CHECK(water_risk(match, 32, 10, 1) == RIGHT_RISK);
    CHECK(water_risk(match, 32, 27, -1) == LEFT_RISK);
    // In the water, or falling to it from where it stands.
    CHECK(water_risk(match, 70, 10, 1) == 0x13333);
    CHECK(water_risk(match, 32, 40, 1) == 0x13333);

    // A wall stops the walk.
    field.world.solid(40, 0, 46, 30);
    CHECK(water_risk(match, 32, 27, 1) == 0);

    // A step 3 pixels up and down again, and a drop of 7 that stays out of
    // the water, do not: the walk falls in at the floor's end all the same.
    Field steps;
    steps.world.state.landscape.mask = empty_mask(64, 64);
    steps.world.solid(10, 30, 64, 64);
    steps.world.solid(0, 37, 10, 64);
    steps.world.solid(20, 27, 24, 30);
    steps.world.state.data.frame.water_level = 60;
    CHECK(water_risk(steps.world.state, 32, 27, -1) == LEFT_RISK);
}

TEST_CASE("a walker's body meets land at the top-left pixel of its box too", "[computer]") {
    // A pixel at the top-left of the first step's box: the walker climbs
    // over it, 5 pixels up, and falls back to the floor beyond.
    Field climb;
    climb.world.solid(31, 25, 32, 26);
    CHECK(water_risk(climb.world.state, 32, 27, 1) == RIGHT_RISK);

    // A pixel at the top-left of the box a pixel lower: the walker stands
    // on it, then drops to the floor at its first step.
    Field perch;
    perch.world.solid(30, 9, 31, 10);
    CHECK(water_risk(perch.world.state, 32, 10, 1) == RIGHT_RISK);
}

TEST_CASE("a walk that does not fall within 256 steps has the least risk", "[computer]") {
    Field field;
    field.world.state.landscape.mask = empty_mask(400, 64);
    field.world.solid(0, 30, 400, 64);
    CHECK(water_risk(field.world.state, 32, 27, 1) == 0x3333);
}

TEST_CASE("a place scores its height, its water risk and the danger near it", "[computer]") {
    Field field;
    CHECK(field.score_at(32, 27, 20) == (-7 * 20) - FLOOR_RISK);

    // An enemy worm 10 pixels off; a worm of its own team counts double, a
    // worm with no health eightfold.
    field.put(field.world.worm_id(2, 1), 42, 27);
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK - NEAR);
    field.put(field.world.worm_id(2, 1), 1000, 27);
    field.put(field.world.worm_id(1, 2), 42, 27);
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK - (2 * NEAR));
    field.world.state.data.teams.teams[0].worms[1].health = 0;
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK - (((0x1000000 - (10 * PIXEL)) * 8) >> 16));
    field.put(field.world.worm_id(1, 2), 1000, 27);
    field.world.state.data.teams.teams[0].worms[1].health = 100;

    // Its own worm is no danger.
    field.put(field.me, 42, 27);
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK);
}

TEST_CASE("mines, projectiles and oil drums near a place lower its score", "[computer]") {
    Field field;
    Mine& mine = field.world.state.objects.get<Mine>(field.add_mine(42, 27));
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK - (3 * NEAR));
    mine.block.arm_ms = 20;
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK - (3 * (((0x1000000 - (10 * PIXEL)) * 10) >> 16)));
    mine.block.arm_ms = 0;
    mine.block.set_off = 1;
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK - (3 * (((0x1000000 - (10 * PIXEL)) * 10) >> 16)));
    mine.block.dud = 1;
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK);

    // Anything else in the mines' list counts as a mine not yet arming.
    Field other;
    other.world.add_stone(42, 27, 0, Layer::MINES);
    CHECK(other.score_at(32, 27, 27) == -FLOOR_RISK - (3 * NEAR));

    Field projectile;
    projectile.world.add_stone(42, 27, 0, Layer::PROJECTILES);
    projectile.world.add_stone(32, 27, 0, Layer::GRAVESTONES);
    CHECK(projectile.score_at(32, 27, 27) == -FLOOR_RISK - (10 * NEAR));

    Field drum;
    drum.world.add_stone(22, 27, 0, Layer::OIL_DRUMS);
    // Beyond 256 pixels, nothing.
    drum.world.add_stone(32, 400, 0, Layer::OIL_DRUMS);
    CHECK(drum.score_at(32, 27, 27) == -FLOOR_RISK - (4 * NEAR));
}

TEST_CASE("a world with nothing in it scores every place 0", "[computer]") {
    Field field;
    for (const ObjectId id : std::vector<ObjectId>(field.world.state.world.entities.slots().begin(),
                                                   field.world.state.world.entities.slots().end())) {
        field.world.state.world.entities.empty_slot(id);
    }

    CHECK(field.score_at(32, 27, 0) == 0);
}

TEST_CASE("danger is present when a worm has no health, a mine is arming or a projectile flies", "[computer]") {
    Field field;
    const MatchState& match = field.world.state;
    CHECK_FALSE(danger_present(match, field.me));

    // An empty slot in the world's list is passed over.
    const ObjectId gone = field.world.add_stone(32, 27, 0, Layer::PROJECTILES);
    field.world.state.world.entities.empty_slot(gone);
    CHECK_FALSE(danger_present(match, field.me));
    CHECK(field.score_at(32, 27, 27) == -FLOOR_RISK);
    CHECK_FALSE(nearest_in_layers(match, 0, 0, layer_bit(Layer::PROJECTILES)).has_value());

    // Not its own worm.
    field.world.state.data.teams.teams[0].worms[0].health = 0;
    CHECK_FALSE(danger_present(match, field.me));
    field.world.state.data.teams.teams[1].worms[0].health = 0;
    CHECK(danger_present(match, field.me));
    field.world.state.data.teams.teams[1].worms[0].health = 100;

    Mine& mine = field.world.state.objects.get<Mine>(field.add_mine(10, 10));
    field.world.add_stone(20, 20, 0, Layer::MINES);
    field.world.add_stone(20, 20, 0, Layer::OIL_DRUMS);
    CHECK_FALSE(danger_present(match, field.me));
    mine.block.arm_ms = 20;
    CHECK(danger_present(match, field.me));
    mine.block.arm_ms = 0;
    field.world.add_stone(20, 20, 0, Layer::PROJECTILES);
    CHECK(danger_present(match, field.me));
}

TEST_CASE("the best spot is the highest, the earlier of equals, kept to the target's side if asked", "[computer]") {
    Field field;
    const auto pick = [&](std::span<const ComputerSpot> spots, std::int32_t target_x, std::uint32_t flags) {
        return pick_spot(field.world.state, field.block, field.me, spots, target_x * PIXEL, 27 * PIXEL, flags);
    };
    const std::array<ComputerSpot, 4> spots{{{.x = 10, .y = 27, .walk = 0},
                                             {.x = 20, .y = 20, .walk = 0},
                                             {.x = 30, .y = 20, .walk = 0},
                                             {.x = 50, .y = 25, .walk = 0}}};
    CHECK(pick(spots, 0, 0) == 1);
    CHECK(pick({}, 0, 0) == -1);

    // The worm is at 32: with the target at 25, nothing left of it; at 40,
    // nothing right of it; at 32, anything.
    const std::array<ComputerSpot, 2> apart{{{.x = 10, .y = 10, .walk = 0}, {.x = 50, .y = 27, .walk = 0}}};
    CHECK(pick(apart, 25, 0) == 0);
    CHECK(pick(apart, 25, KEEP_TO_TARGET_SIDE) == 1);
    CHECK(pick(apart, 40, KEEP_TO_TARGET_SIDE) == 0);
    CHECK(pick(apart, 32, KEEP_TO_TARGET_SIDE) == 0);

    // Far from the target outweighs the height.
    CHECK(pick(apart, 0, FAR_FROM_TARGET) == 1);
}

TEST_CASE("the spot by a crate is the one nearest a crate, within 28 pixels", "[computer]") {
    Field field;
    ComputerBlock& block = field.block;
    block.spot_count = 3;
    block.spots[0] = {.x = 10, .y = 27, .walk = 0};
    block.spots[1] = {.x = 40, .y = 27, .walk = 0};
    block.spots[2] = {.x = 50, .y = 27, .walk = 0};
    const MatchState& match = field.world.state;
    CHECK_FALSE(spot_near_crate(match, block).has_value());

    // Too far.
    field.world.add_stone(90, 27, 0, Layer::CRATES);
    CHECK_FALSE(spot_near_crate(match, block).has_value());
    CHECK(nearest_in_layers(match, 50 * PIXEL, 27 * PIXEL, layer_bit(Layer::CRATES)) == 40 * PIXEL);

    // 28 pixels from the third spot, then nearer the second.
    field.world.add_stone(78, 27, 0, Layer::CRATES);
    CHECK(spot_near_crate(match, block) == 2);
    field.world.add_stone(30, 30, 0, Layer::UNKNOWN_12);
    CHECK(spot_near_crate(match, block) == 1);
    field.world.add_stone(200, 27, 0, Layer::CRATES);
    CHECK(spot_near_crate(match, block) == 1);
    CHECK(nearest_in_layers(match, 0, 0, layer_bit(Layer::OIL_DRUMS)) == std::nullopt);
}
