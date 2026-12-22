// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons from Worms Reloaded and Worms W.M.D as its matches
// build them: the Bunker Busters, the Gas Pump, the Poison Strike, the
// Ferrets, the Termites, the Gas Grenade and the OMG Strike.
#include <objects/gas_cloud.hh>
#include <objects/mine.hh>
#include <setup/bt_weapon_defaults.hh>
#include <setup/weapon_defaults.hh>
#include <weapons/air_strike.hh>
#include <weapons/bunker_buster.hh>
#include <weapons/launch.hh>
#include <weapons/orbital_laser.hh>
#include <weapons/projectile.hh>
#include <weapons/termite.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <world/explosions.hh>
#include <worms/worm.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/events/explosion_effects.hh>
#include <wh/sim/events/sound.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/projectile.hh>

#include <support/bt_field.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>
#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

using namespace wh::sim;
using testing::blasts_of;
using testing::dropped;
using testing::Field;
using testing::GROUND;
using testing::queued;
using testing::SIDE;
using testing::weapon_of;
using wh::ids::Sound;
using wh::math::Fixed;
using wh::sim::testing::px;

namespace {

// A Bunker Buster of `kind` over (x, GROUND - 1), touching the land.
ObjectId drilling(Field& field, Weapon kind, std::int32_t x) {
    const ObjectId id = field.drop(dropped(kind), Field::launch_at(x, GROUND - 1));
    REQUIRE(id != NO_OBJECT);
    CHECK(field.flight(id) == Flight::BUNKER_BUSTER);
    CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    CHECK(field.flight(id) == Flight::BUNKER_DRILLING);
    return id;
}

// Its time is up at its next frame.
void blow_up(Field& field, ObjectId id) {
    set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
    field.frame(id);
    CHECK(field.gone(id));
}

}  // namespace

TEST_CASE("the Bunker Busters and the OMG Strike come down alone, straight above their point",
          "[reloaded weapons][bt weapons]") {
    for (const Weapon kind : {Weapon::BUNKER_BUSTER, Weapon::SUPER_BUNKER_BUSTER, Weapon::OMG_STRIKE}) {
        Field field;
        field.state.world.water.gravity = 0x4000;
        LaunchParams launch = Field::launch_at(250, 150);
        launch.speed_x = px(1);
        field.call(field.worm_id(1, 1),
                   [&](auto&, MatchDelivery& delivery) { launch_air_strike(delivery, weapon_of(kind), launch); });
        const std::vector<ObjectId> shots = field.shots();
        REQUIRE(shots.size() == 1);
        const EntityBlock& entity = field.projectile(shots[0]).entity.block;
        CHECK(entity.x == px(250));
        CHECK(entity.y == px(-208));
        CHECK(entity.speed_x == Fixed());
    }
}

TEST_CASE("a Bunker Buster drills straight down as far as it goes and blows up there",
          "[reloaded weapons][bt weapons]") {
    Field field;
    const ObjectId id = drilling(field, Weapon::BUNKER_BUSTER, 250);
    std::int32_t frames = 0;
    while (!field.gone(id) && frames < 1000) {
        field.frame(id);
        ++frames;
    }

    CHECK(frames == DRILL_FRAMES + 1);
    // Its tunnel is the cut's width, and its blast is at the bottom.
    CHECK_FALSE(field.land(250, GROUND));
    CHECK_FALSE(field.land(250, GROUND + 100));
    CHECK_FALSE(field.land(241, GROUND + 100));
    CHECK(field.land(238, GROUND + 100));
    CHECK(field.land(262, GROUND + 100));
    CHECK_FALSE(field.land(250, GROUND + 205));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
    CHECK(field.state.transient.weapon_load == 0);
}

TEST_CASE("a Bunker Buster falls on out of land that ends, and lands again", "[reloaded weapons][bt weapons]") {
    Field field;
    // A shelf 40 pixels thick over a cave.
    field.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    field.solid(0, GROUND, SIDE, GROUND + 40);
    field.solid(0, 400, SIDE, SIDE);
    const ObjectId id = drilling(field, Weapon::BUNKER_BUSTER, 250);
    for (std::int32_t frames = 0; field.flight(id) == Flight::BUNKER_DRILLING && frames < 100; ++frames) {
        field.frame(id);
    }

    CHECK_FALSE(field.gone(id));
    CHECK(field.flight(id) == Flight::BUNKER_BUSTER);
    const EntityBlock& entity = field.projectile(id).entity.block;
    CHECK(entity.settle_hold == 0);
    CHECK(entity.speed_y > Fixed());
    CHECK(blasts_of(field).empty());

    // It drills again where it lands, only as long as it had left.
    const std::int32_t drilled = field.block(id).dig_time;
    CHECK(drilled > 0);
    CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    CHECK(field.flight(id) == Flight::BUNKER_DRILLING);
    CHECK(field.block(id).dig_time == drilled);

    // Water ends its drilling too.
    field.state.data.frame.water_level = 100;
    field.frame(id);
    CHECK(field.flight(id) == Flight::BUNKER_BUSTER);
}

TEST_CASE("a Bunker Buster blows up on what it can't drill through", "[reloaded weapons][bt weapons]") {
    // A worm in its way.
    Field field;
    field.place_worm(2, 1, 250, GROUND + 4);
    const ObjectId id = drilling(field, Weapon::BUNKER_BUSTER, 250);
    for (std::int32_t frames = 0; !field.gone(id) && frames < 10; ++frames) {
        field.frame(id);
    }

    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});

    // And on a worm it falls on, at once.
    Field open;
    open.place_worm(2, 1, 250, GROUND - 1);
    const ObjectId falling = open.drop(dropped(Weapon::BUNKER_BUSTER), Field::launch_at(250, 100));
    REQUIRE(falling != NO_OBJECT);
    CHECK(open.hit(falling, open.worm_id(2, 1), HitSide::DOWN));
    open.frame(falling);
    CHECK(open.gone(falling));
    CHECK(blasts_of(open) == std::vector<std::int32_t>{250});
}

TEST_CASE("the fire key sets a Super Bunker Buster off to both sides, only as it drills",
          "[reloaded weapons][bt weapons]") {
    Field field;
    const ObjectId falling = field.drop(dropped(Weapon::SUPER_BUNKER_BUSTER), Field::launch_at(250, 100));
    REQUIRE(falling != NO_OBJECT);
    field.fire_key(falling);
    CHECK(field.flight(falling) == Flight::BUNKER_BUSTER);

    const ObjectId id = drilling(field, Weapon::SUPER_BUNKER_BUSTER, 250);
    field.frame(id);
    field.fire_key(id, 2);
    CHECK(field.flight(id) == Flight::BUNKER_DRILLING);
    field.fire_key(id);
    CHECK(field.flight(id) == Flight::BUNKER_BLASTS);

    // One where it is, then four pairs, each 53 pixels farther out.
    field.frame(id);
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
    for (std::int32_t frame = 1; frame < SIDE_BLAST_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(blasts_of(field).size() == 1);
    field.frame(id);
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250, 303, 197});
    for (std::int32_t frames = 0; !field.gone(id) && frames < 100; ++frames) {
        field.frame(id);
    }

    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250, 303, 197, 356, 144, 409, 91, 462, 38});

    // Left alone it blows up once, as the Bunker Buster does.
    Field alone;
    const ObjectId left = drilling(alone, Weapon::SUPER_BUNKER_BUSTER, 250);
    for (std::int32_t frames = 0; !alone.gone(left) && frames < 1000; ++frames) {
        alone.frame(left);
    }

    CHECK(blasts_of(alone).size() == 1);
}

TEST_CASE("the Gas Pump lets out a cloud every fourth shot, hissing", "[reloaded weapons][bt weapons]") {
    Field field;
    LaunchParams launch = Field::launch_at(100, 100);
    launch.speed_x = px(6);
    launch.speed_y = px(-3);
    Worm& worm = field.worm(1, 1);
    for (std::int32_t shot = 1; shot <= 100; ++shot) {
        worm.block.burst_shots = shot;
        field.call(field.worm_id(1, 1),
                   [&](auto&, MatchDelivery& delivery) { launch_shot(delivery, weapon_of(Weapon::GAS_PUMP), launch); });
    }

    const std::vector<GasCloudBlock> clouds = field.clouds();
    REQUIRE(clouds.size() == 25);
    CHECK(clouds[0].speed_x == px(2));
    CHECK(clouds[0].speed_y == px(-1));
    CHECK(clouds[0].strength == 5);
    CHECK(clouds[0].team == 1);
    CHECK(field.shots().empty());
    const auto loops = field.events.told<SoundStarted>();
    CHECK(std::ranges::any_of(loops, [](const SoundStarted& started) {
        return started.loop && started.sound == Sound{wh::ids::bt_effect(wh::ids::BtSound::GAS_HISS)};
    }));

    // No launcher, no gas.
    Field bare;
    bare.state.objects.remove(bare.launcher);
    bare.with_delivery(
        [](MatchDelivery& delivery) { release_gas_cloud(delivery, px(100), px(100), Fixed(), Fixed(), 5, 1); });
    CHECK(bare.clouds().empty());
}

TEST_CASE("a Poison Strike's canister hurts little and poisons the worms near it", "[reloaded weapons][bt weapons]") {
    Field field;
    field.place_worm(2, 1, 250 + 40, GROUND - 1);
    const ObjectId id = field.drop(dropped(Weapon::POISON_STRIKE), Field::launch_at(250, GROUND - 5));
    REQUIRE(id != NO_OBJECT);
    CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(queued(field, wh::ids::BtSound::GAS_BURST) == 1);
    CHECK(field.worm(2, 1).block.poisoned_by != 0);
    CHECK(field.worm(1, 1).block.poisoned_by == 0);
    CHECK(strike_settings(weapon_of(Weapon::POISON_STRIKE)).drops == 5);
}

TEST_CASE("a Ferret blows up on the first worm it touches but its own, as no other animal does",
          "[reloaded weapons][bt weapons]") {
    const auto blasts_at = [](Weapon kind, std::uint32_t team, std::int32_t worm_x, std::int32_t worm_y,
                              std::uint32_t slot = 1) {
        Field field({2, 1});
        field.place_worm(1, 2, 300, 30);
        field.place_worm(1, 1, 300, 90);
        field.place_worm(2, 1, 300, 60);
        field.place_worm(team, slot, worm_x, worm_y);
        const ShotSet shots = weapon_settings<LaunchSettings>(weapon_of(kind)).shots;
        LaunchParams launch = Field::launch_at(100, 100);
        const ObjectId id = field.drop(shots, launch);
        REQUIRE(id != NO_OBJECT);
        field.block(id).launch.team = 1;
        field.block(id).launch.worm = 1;
        field.frame(id);
        field.frame(id);
        return blasts_of(field).size();
    };
    CHECK(blasts_at(Weapon::FERRETS, 2, 106, 96) == 1);
    CHECK(blasts_at(Weapon::FERRETS, 1, 106, 96) == 0);
    // Its team-mate is no more spared than an enemy.
    CHECK(blasts_at(Weapon::FERRETS, 1, 106, 96, 2) == 1);
    CHECK(blasts_at(Weapon::SHEEP, 2, 106, 96) == 0);
    // Each side of it, above and below, where it no longer touches.
    CHECK(blasts_at(Weapon::FERRETS, 2, 125, 96) == 0);
    CHECK(blasts_at(Weapon::FERRETS, 2, 75, 96) == 0);
    CHECK(blasts_at(Weapon::FERRETS, 2, 100, 80) == 0);
    CHECK(blasts_at(Weapon::FERRETS, 2, 100, 130) == 0);
}

TEST_CASE("the Ferrets and the Termites are let go in threes, half a second apart, from their worm",
          "[reloaded weapons][bt weapons]") {
    for (const Weapon kind : {Weapon::FERRETS, Weapon::TERMITES}) {
        CAPTURE(kind);
        Field field;
        const ShotSet shots = weapon_settings<LaunchSettings>(weapon_of(kind)).shots;
        const ObjectId first = field.drop(shots, Field::launch_at(100, 100));
        REQUIRE(first != NO_OBJECT);
        for (std::int32_t frame = 0; frame < 24; ++frame) {
            field.frame(first);
        }

        CHECK(field.shots().size() == 1);
        field.place_worm(1, 1, 60, 90);
        field.frame(first);
        field.frame(first);
        std::vector<ObjectId> pack = field.shots();
        REQUIRE(pack.size() == 2);
        CHECK(field.block(pack[1]).launch.x == px(60));
        CHECK(field.block(pack[1]).launch.y == px(90));
        CHECK(field.block(pack[1]).fragments[pack_fragment::PLACE] == 1);
        CHECK(field.worm(1, 1).entity.block.targetable == 1);

        // One that is gone before its time lets go the next at once, and the
        // third lets go none.
        blow_up(field, pack[1]);
        pack = field.shots();
        REQUIRE(pack.size() == 2);
        CHECK(field.block(pack[1]).fragments[pack_fragment::PLACE] == 2);
        CHECK(field.block(pack[1]).fragments[pack_fragment::LEFT] == 0);
        blow_up(field, pack[1]);
        CHECK(field.shots().size() == 1);
    }

    // With no worm any more the next starts where the one before did.
    Field orphaned;
    LaunchParams launch = Field::launch_at(100, 100);
    launch.worm = 0;
    const ObjectId first = orphaned.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TERMITES)).shots, launch);
    REQUIRE(first != NO_OBJECT);
    for (std::int32_t frame = 0; frame < 26; ++frame) {
        orphaned.frame(first);
    }

    const std::vector<ObjectId> pack = orphaned.shots();
    REQUIRE(pack.size() == 2);
    CHECK(orphaned.block(pack[1]).launch.x == px(100));
}

TEST_CASE("a Termite digs a tunnel that keeps to the land", "[reloaded weapons][bt weapons]") {
    for (const std::int32_t way : {-1, 1}) {
        CAPTURE(way);
        Field field;
        LaunchParams launch = Field::launch_at(250, GROUND - 1);
        launch.speed_x = px(way);
        const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TERMITES)).shots, launch);
        REQUIRE(id != NO_OBJECT);
        CHECK(field.hit(id, field.landscape, HitSide::DOWN));
        CHECK(field.flight(id) == Flight::TERMITE_DIGGING);
        std::int32_t frames = 0;
        std::int32_t dug = 0;
        while (!field.gone(id) && frames < 1000) {
            field.frame(id);
            if (!field.gone(id)) {
                const EntityBlock& entity = field.projectile(id).entity.block;
                CHECK(entity.y.whole() < SIDE - 10);
                dug += field.land(entity.x.whole(), entity.y.whole()) ? 0 : 1;
            }

            ++frames;
        }

        CHECK(field.gone(id));
        CHECK(frames <= TERMITE_FRAMES + 1);
        CHECK(dug > 60);
        CHECK(blasts_of(field).empty());
        CHECK(field.health(2) == 100);
    }

    // With nothing left to dig it is soon done.
    Field thin;
    thin.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    thin.solid(240, GROUND, 260, GROUND + 4);
    const ObjectId id = thin.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TERMITES)).shots,
                                  Field::launch_at(250, GROUND - 1));
    CHECK(thin.hit(id, thin.landscape, HitSide::DOWN));
    std::int32_t frames = 0;
    while (!thin.gone(id) && frames < 1000) {
        thin.frame(id);
        ++frames;
    }

    CHECK(frames < 40);
}

TEST_CASE("a Gas Grenade lets out twenty clouds, each its own way", "[reloaded weapons][bt weapons]") {
    Field field;
    const ObjectId id =
        field.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::GAS_GRENADE)).shots, Field::launch_at(250, 150));
    REQUIRE(id != NO_OBJECT);
    set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
    CHECK(queued(field, wh::ids::BtSound::GAS_BURST) == 1);
    const std::vector<GasCloudBlock> clouds = field.clouds();
    REQUIRE(clouds.size() == 20);
    bool left = false;
    bool right = false;
    for (const GasCloudBlock& cloud : clouds) {
        CHECK(cloud.strength == 5);
        CHECK(cloud.team == 1);
        CHECK(cloud.speed_x >= px(-3));
        CHECK(cloud.speed_x <= px(3));
        CHECK(cloud.speed_y > px(-3));
        CHECK(cloud.speed_y <= Fixed());
        left = left || cloud.speed_x < Fixed();
        right = right || cloud.speed_x > Fixed();
    }

    CHECK(left);
    CHECK(right);
}

TEST_CASE("the OMG Strike charges, then burns down past its point", "[reloaded weapons][bt weapons]") {
    Field field;
    field.place_worm(2, 1, 280, GROUND - 1);
    field.place_worm(1, 1, 300, GROUND - 1);
    LaunchParams launch = Field::launch_at(250, 0);
    launch.target_y = px(GROUND);
    const ObjectId id = field.drop(dropped(Weapon::OMG_STRIKE), launch);
    REQUIRE(id != NO_OBJECT);
    CHECK(field.flight(id) == Flight::LASER);
    for (std::int32_t frame = 0; frame < LASER_CHARGE_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(queued(field, wh::ids::BtSound::LASER_CHARGE) == 1);
    CHECK(field.block(id).heading == 0);
    CHECK(field.health(2) == 100);

    // It reaches 24 pixels farther each frame, and strikes the worm under it
    // once; one 50 pixels to the side it misses.
    std::int32_t frames = 0;
    while (!field.gone(id) && frames < 200) {
        field.frame(id);
        ++frames;
    }

    CHECK(frames == ((GROUND + LASER_PAST_TARGET) / LASER_PIXELS_A_FRAME) + LASER_LINGER_FRAMES);
    CHECK(field.health(2) == 100 - LASER_DAMAGE);
    CHECK(field.health(1) == 100);
    CHECK_FALSE(field.land(250, GROUND + 100));
    CHECK_FALSE(field.land(220, GROUND + 100));
    CHECK_FALSE(field.land(280, GROUND + 100));
    CHECK(field.land(200, GROUND + 100));
    CHECK(field.land(250, GROUND + LASER_PAST_TARGET + 12));

    // It throws a worm to either side, away from its middle.
    Field left;
    left.place_worm(2, 1, 235, GROUND - 1);
    const ObjectId other = left.drop(dropped(Weapon::OMG_STRIKE), launch);
    for (std::int32_t frame = 0; !left.gone(other) && frame < 200; ++frame) {
        left.frame(other);
    }

    CHECK(left.worm(2, 1).entity.block.speed_x < Fixed{});
    CHECK(field.state.transient.weapon_load == 0);

    // It has no fire key and goes off for no blast.
    Field steady;
    const ObjectId beam = steady.drop(dropped(Weapon::OMG_STRIKE), launch);
    steady.fire_key(beam);
    CHECK(steady.flight(beam) == Flight::LASER);
}

TEST_CASE("a Termite turns from the water, and digs on straight with no land about", "[reloaded weapons][bt weapons]") {
    Field low;
    low.state.data.frame.water_level = GROUND + 30;
    LaunchParams launch = Field::launch_at(250, GROUND - 1);
    launch.speed_x = px(1);
    const ObjectId id = low.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TERMITES)).shots, launch);
    REQUIRE(id != NO_OBJECT);
    CHECK(low.hit(id, low.landscape, HitSide::DOWN));
    for (std::int32_t frame = 0; !low.gone(id) && frame < 400; ++frame) {
        low.frame(id);
        if (!low.gone(id)) {
            CHECK(low.projectile(id).entity.block.y.whole() < GROUND + 30);
        }
    }

    Field bare;
    bare.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    bare.solid(250, GROUND, 251, GROUND + 1);
    const ObjectId lost = bare.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TERMITES)).shots, launch);
    REQUIRE(lost != NO_OBJECT);
    CHECK(bare.hit(lost, bare.landscape, HitSide::DOWN));
    bare.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    const std::int32_t heading = bare.block(lost).heading;
    bare.frame(lost);
    // Only its own wandering turns it.
    CHECK(bare.block(lost).heading == heading + bare.block(lost).surfaced);
}
