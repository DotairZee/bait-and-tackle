// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's vehicles and mounted guns: how each drives, jumps, flies,
// floats and bores, what its gun does, and what hits do to it and its worm.
#include <match/send.hh>
#include <objects/vehicle.hh>
#include <weapons/projectile.hh>
#include <world/explosions.hh>
#include <worms/worm_riding.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/events/land_edit.hh>
#include <wh/sim/events/sound.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/vehicles.hh>

#include <support/bt_field.hh>
#include <support/garage.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <type_traits>
#include <utility>

using namespace wh::sim;
using testing::Garage;
using testing::held;
using testing::HeldKeys;
using testing::MEADOW;
using testing::px;
using testing::queued;
using testing::SEA;
using testing::SHORE;
using wh::ids::BtSound;
using wh::math::Fixed;

namespace {

constexpr HeldKeys LEFT{.left = true};
constexpr HeldKeys RIGHT{.right = true};
constexpr HeldKeys UP{.up = true};
constexpr HeldKeys DOWN{.down = true};
constexpr std::int32_t LEVEL = 0x8000;

std::int32_t foot_of(Garage& garage, ObjectId id) {
    return garage.body_of(id).y.whole() + (traits_of(garage.ride(id).kind).height + 1) / 2;
}

void hit(Garage& garage, ObjectId id, PushKind kind, std::int32_t damage, std::int32_t dx = 0) {
    garage.call(id, [&](auto&, MatchDelivery& delivery) {
        send_to(delivery, id, Push{.kind = kind, .dx = dx, .damage = damage, .team = 2});
    });
}

void blast(Garage& garage, std::int32_t x, std::int32_t y, std::int32_t size) {
    garage.with_delivery([&](MatchDelivery& delivery) { explode(delivery, px(x), px(y), 100, size, 0, 2); });
}

}  // namespace

TEST_CASE("each kind stands on the land where it is set down, with its health", "[vehicles]") {
    const auto kind = static_cast<VehicleKind>(GENERATE(range(0, static_cast<int>(VEHICLE_KINDS))));
    CAPTURE(std::to_underlying(kind));
    Garage garage;
    const ObjectId id = garage.park(kind, 300);
    CHECK(std::abs(foot_of(garage, id) - MEADOW) <= 1);
    CHECK(garage.ride(id).health == traits_of(kind).health);
    CHECK_FALSE(occupied(garage.ride(id)));
    CHECK(worm_in(garage.state, garage.ride(id)) == nullptr);

    garage.run(id, 10);
    CHECK(garage.body_of(id).x == px(300));
    CHECK(std::abs(foot_of(garage, id) - MEADOW) <= 1);
    // At rest it holds nothing up.
    garage.state.data.frame.physics_countdown = 0;
    garage.run(id, 1);
    CHECK(garage.state.data.frame.physics_countdown == 0);
}

TEST_CASE("the vehicles that drive speed up, turn round and brake", "[vehicles]") {
    const auto kind = GENERATE(VehicleKind::TANK, VehicleKind::MECH, VehicleKind::DRILL_BOAT, VehicleKind::ROCKET_CAR);
    CAPTURE(std::to_underlying(kind));
    Garage garage;
    const ObjectId id = garage.board(kind);
    REQUIRE(garage.state_of_worm(1) == WormState::RIDING);
    garage.run(id, 100, RIGHT);
    CHECK(garage.ride(id).drive == traits_of(kind).top_speed);
    CHECK(garage.ride(id).facing == 1);
    CHECK(garage.body_of(id).x > px(350));
    // Its worm goes with it.
    CHECK(garage.entity(garage.worm_id(1, 1)).x == vehicle_seat(garage.vehicle(id)).x);

    garage.run(id, 200, LEFT);
    CHECK(garage.ride(id).facing == -1);
    CHECK(garage.ride(id).drive == -traits_of(kind).top_speed);
    garage.run(id, 100);
    CHECK(garage.ride(id).drive == 0);
}

TEST_CASE("a mounted gun and an empty vehicle go nowhere by the keys", "[vehicles]") {
    Garage garage;
    const ObjectId gun = garage.board(VehicleKind::MACHINE_GUN);
    garage.run(gun, 50, RIGHT);
    CHECK(garage.body_of(gun).x == px(300));

    // Its worm's turn over, the keys are no longer its own.
    Garage other;
    const ObjectId tank = other.board(VehicleKind::TANK);
    other.worm(1, 1).block.has_turn = 0;
    other.run(tank, 50, RIGHT);
    CHECK(other.body_of(tank).x == px(300));
}

TEST_CASE("a wall stops a vehicle, a step it drives up, and off an edge it falls", "[vehicles]") {
    Garage garage;
    garage.solid(500, MEADOW - 60, 520, MEADOW);
    garage.solid(380, MEADOW - 2, 420, MEADOW);
    const ObjectId id = garage.board(VehicleKind::ROCKET_CAR);
    garage.run(id, 150, RIGHT);
    CHECK(garage.body_of(id).x.whole() + traits_of(VehicleKind::ROCKET_CAR).width / 2 <= 500);
    CHECK(garage.body_of(id).x > px(420));
    CHECK(garage.ride(id).drive == 0);

    Garage edge;
    const ObjectId tank = edge.board(VehicleKind::TANK, SHORE - 60);
    edge.run(tank, 120, RIGHT);
    CHECK(edge.body_of(tank).y > px(MEADOW));
}

TEST_CASE("it leans along the land it stands on", "[vehicles]") {
    Garage garage;
    // A hillside that rises to the right.
    for (std::int32_t x = 300; x < 500; ++x) {
        garage.solid(x, MEADOW - (x - 300) / 4, x + 1, MEADOW);
    }

    const ObjectId id = garage.park(VehicleKind::TANK, 400);
    garage.run(id, 60);
    CHECK(garage.ride(id).lean < 0);
}

TEST_CASE("jumping it crouches first, then leaps ahead or, pressed again, higher", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MECH);
    garage.jump();
    CHECK(garage.ride(id).crouch == traits_of(VehicleKind::MECH).crouch);
    garage.run(id, traits_of(VehicleKind::MECH).crouch + 1);
    CHECK(garage.ride(id).jumps == 1);
    std::int32_t top = MEADOW;
    for (std::int32_t at = 0; at < 200; ++at) {
        garage.run(id, 1);
        top = std::min(top, garage.body_of(id).y.whole());
    }

    CHECK(garage.body_of(id).x > px(340));
    CHECK(garage.ride(id).jumps == 0);

    Garage high;
    const ObjectId other = high.board(VehicleKind::MECH);
    high.jump();
    high.run(other, 2);
    high.jump();
    CHECK(high.ride(other).leaps_high == 1);
    std::int32_t higher = MEADOW;
    for (std::int32_t at = 0; at < 200; ++at) {
        high.run(other, 1);
        higher = std::min(higher, high.body_of(other).y.whole());
    }

    CHECK(std::abs(high.body_of(other).x.whole() - 300) <= 1);
    CHECK(higher < top);

    // The guns and the Helicopter have no jump.
    Garage still;
    const ObjectId gun = still.board(VehicleKind::MORTAR);
    still.jump();
    CHECK(still.ride(gun).crouch == 0);
}

TEST_CASE("the Rocket Car jumps again in the air, once, and steers there", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::ROCKET_CAR);
    garage.jump();
    garage.run(id, 20);
    REQUIRE(garage.ride(id).jumps == 1);
    garage.jump();
    CHECK(garage.ride(id).jumps == 2);
    CHECK(garage.body_of(id).speed_y.raw() == -traits_of(VehicleKind::ROCKET_CAR).second_leap_speed);
    garage.run(id, 4, RIGHT);
    CHECK(garage.body_of(id).speed_x.raw() > 0);
    const Fixed speed = garage.body_of(id).speed_y;
    garage.jump();
    CHECK(garage.body_of(id).speed_y == speed);
}

TEST_CASE("the Mech's jets let it down gently while Up is held", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MECH);
    garage.body_of(id).y = px(100);
    garage.run(id, 40, UP);
    CHECK(garage.ride(id).lifting == 1);
    CHECK(garage.body_of(id).speed_y <= Fixed::from_raw(0x10000));
    CHECK(held(garage, BtSound::MECH_JETS) > 0);
    garage.run(id, 20);
    CHECK(garage.ride(id).lifting == 0);
    CHECK(garage.body_of(id).speed_y > px(2));
}

TEST_CASE("the Mech's feet are heard as it walks", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MECH);
    garage.run(id, 100, RIGHT);
    CHECK(queued(garage, BtSound::MECH_STEP) >= 3);
}

TEST_CASE("the Helicopter takes off, flies either way and lands", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::HELICOPTER);
    garage.run(id, 60, UP);
    CHECK(garage.body_of(id).y < px(MEADOW - 80));
    garage.run(id, 40, {.right = true, .up = true});
    CHECK(garage.body_of(id).speed_x.raw() > 0);
    CHECK(garage.ride(id).lean > 0);
    garage.run(id, 100, {.left = true, .up = true});
    CHECK(garage.body_of(id).speed_x.raw() < 0);
    CHECK(garage.ride(id).lean < 0);
    garage.run(id, 400, DOWN);
    CHECK(std::abs(foot_of(garage, id) - MEADOW) <= 2);
    CHECK(garage.ride(id).lean == 0);
}

TEST_CASE("the Helicopter keeps to the map's sides and below its ceiling", "[vehicles]") {
    for (const bool left : {true, false}) {
        CAPTURE(left);
        Garage garage;
        const ObjectId id = garage.board(VehicleKind::HELICOPTER);
        garage.body_of(id).y = px(100);
        garage.run(id, 500, {.left = left, .right = !left, .up = true});
        CHECK(garage.body_of(id).x > px(-60));
        CHECK(garage.body_of(id).x < px(testing::FIELD_WIDTH + 60));
        CHECK(garage.body_of(id).y > px(-400));
    }
}

TEST_CASE("the Helicopter bounces off what it flies into", "[vehicles]") {
    Garage garage;
    garage.solid(420, 0, 440, MEADOW);
    garage.solid(0, 0, 440, 60);
    const ObjectId id = garage.board(VehicleKind::HELICOPTER);
    garage.run(id, 20, UP);
    bool turned = false;
    for (std::int32_t at = 0; at < 200 && !turned; ++at) {
        garage.run(id, 1, RIGHT);
        turned = garage.ride(id).thrust_x < 0;
    }

    CHECK(turned);
    CHECK_FALSE(garage.events.told<SparkThrown>().empty());

    bool pushed_down = false;
    for (std::int32_t at = 0; at < 300 && !pushed_down; ++at) {
        garage.run(id, 1, UP);
        pushed_down = garage.ride(id).thrust_y < 0;
    }

    CHECK(pushed_down);
}

TEST_CASE("the Drillboat floats, sails, and stays by the map", "[vehicles]") {
    for (const bool left : {true, false}) {
        CAPTURE(left);
        Garage garage;
        garage.state.landscape.mask = testing::empty_mask(testing::FIELD_WIDTH, testing::FIELD_HEIGHT);
        const ObjectId id = garage.board(VehicleKind::DRILL_BOAT, 1000);
        garage.run(id, 100);
        CHECK(garage.ride(id).afloat == 1);
        CHECK(garage.body_of(id).drowned == 0);
        CHECK(garage.body_of(id).y < px(SEA));
        const Fixed level = garage.body_of(id).y;
        garage.run(id, 1500, left ? LEFT : RIGHT);
        CHECK(garage.body_of(id).y == level);
        CHECK(garage.ride(id).drive == 0);
        CHECK(garage.body_of(id).x > px(-20));
        CHECK(garage.body_of(id).x < px(testing::FIELD_WIDTH + 20));

        // Lying there it does not keep the turn waiting.
        garage.state.data.frame.physics_countdown = 0;
        garage.run(id, 1);
        CHECK(garage.state.data.frame.physics_countdown == 0);
        garage.jump();
        CHECK(garage.ride(id).crouch > 0);
        garage.run(id, 25);
        CHECK(garage.body_of(id).y < level);
    }
}

TEST_CASE("every other vehicle sinks, and its worm is thrown out to swim", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::TANK, SHORE - 60);
    garage.run(id, 1);
    garage.body_of(id).x = px(1000);
    garage.body_of(id).y = px(SEA + 20);
    garage.body_of(id).resting = 0;
    garage.run(id, 8);
    CHECK_FALSE(garage.events.told<BubbleReleased>().empty());
    CHECK_FALSE(occupied(garage.ride(id)));
    CHECK(garage.state_of_worm(1) == WormState::FLYING);
    // Past the bottom it is gone.
    garage.body_of(id).y = px(SEA + 300);
    garage.run(id, 1);
    CHECK(garage.gone(id));

    // A wreck that has sunk does not blow up.
    Garage wreck;
    const ObjectId sunk = wreck.park(VehicleKind::TANK, 1000);
    wreck.ride(sunk).wrecked = 1;
    wreck.body_of(sunk).y = px(SEA + 20);
    wreck.run(sunk, 3);
    CHECK_FALSE(wreck.gone(sunk));
}

TEST_CASE("one dropped comes down slowly on its parachute", "[vehicles]") {
    Garage garage;
    const ObjectId id = construct_vehicle(garage.state, garage.launcher, VehicleKind::TANK, px(300), px(100), true);
    CHECK(garage.ride(id).parachute == 1);
    garage.run(id, 100);
    CHECK(garage.ride(id).parachute == 1);
    CHECK(garage.body_of(id).speed_y <= px(2));
    garage.run(id, 300);
    CHECK(garage.ride(id).parachute == 0);
    CHECK(std::abs(foot_of(garage, id) - MEADOW) <= 1);
}

TEST_CASE("coming down hard it kicks up dust", "[vehicles]") {
    Garage garage;
    const ObjectId id = construct_vehicle(garage.state, garage.launcher, VehicleKind::TANK, px(300), px(100), false);
    garage.body_of(id).y = px(100);
    garage.body_of(id).resting = 0;
    garage.run(id, 10);
    const std::size_t before = garage.events.told<DustPuffed>().size();
    garage.run(id, 150);
    CHECK(garage.events.told<DustPuffed>().size() >= before + 6);
}

TEST_CASE("Up and Down aim the Tank's gun and the mounted ones", "[vehicles]") {
    Garage garage;
    const ObjectId tank = garage.board(VehicleKind::TANK);
    garage.run(tank, 100, DOWN);
    CHECK(garage.ride(tank).aim == LEVEL);
    garage.run(tank, 100, UP);
    CHECK(garage.ride(tank).aim == 0x10000);
    CHECK(vehicle_aim(garage.ride(tank)).dy.raw() < -0xF000);

    Garage other;
    const ObjectId gun = other.board(VehicleKind::MACHINE_GUN);
    other.run(gun, 100, DOWN);
    CHECK(other.ride(gun).aim == 0x800);
    other.run(gun, 200, UP);
    CHECK(other.ride(gun).aim == 0xF800);
    // A mounted gun's worm turns it round.
    other.ride(gun).aim = LEVEL;
    other.run(gun, 1, LEFT);
    CHECK(vehicle_aim(other.ride(gun)).dx.raw() < -0xF000);

    // The Helicopter's points down whatever its worm presses.
    Garage sky;
    const ObjectId helicopter = sky.board(VehicleKind::HELICOPTER);
    sky.run(helicopter, 20, UP);
    CHECK(sky.ride(helicopter).aim == 0);
}

TEST_CASE("the Tank fires six shells in pairs, which spare it and its worm", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::TANK);
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::BURST);
    garage.run(id, 1);
    CHECK(garage.shots().size() == 1);
    CHECK(garage.ride(id).gun_wait == 15);
    garage.run(id, 15);
    CHECK(garage.shots().size() == 2);
    CHECK(garage.ride(id).gun_wait == 75);
    garage.run(id, 400);
    CHECK(garage.shots().size() == 6);
    CHECK(queued(garage, BtSound::TANK_SHOT) == 6);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(garage.ride(id).health == traits_of(VehicleKind::TANK).health);
    CHECK(garage.health(1) == 100);
    // One attack a turn.
    garage.manager().turn.retreat_active = 1;
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::NONE);
}

TEST_CASE("the Mortar throws three bombs", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MORTAR);
    garage.run(id, 10, UP);
    garage.fire();
    garage.run(id, 300);
    CHECK(garage.shots().size() == 3);
    CHECK(queued(garage, BtSound::MORTAR_SHOT) == 3);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
}

TEST_CASE("the guns fire on by themselves until their rounds are out or Fire stops them", "[vehicles]") {
    struct Gun {
        VehicleKind kind;
        std::int32_t rounds;
        BtSound sound;
    };

    const Gun gun = GENERATE(Gun{VehicleKind::HELICOPTER, 50, BtSound::MOUNTED_SHOT},
                             Gun{VehicleKind::MACHINE_GUN, 50, BtSound::MOUNTED_SHOT},
                             Gun{VehicleKind::FLAMETHROWER, 60, BtSound::GAS_HISS});
    CAPTURE(std::to_underlying(gun.kind));
    Garage garage;
    const ObjectId id = garage.board(gun.kind);
    garage.fire();
    garage.run(id, 500);
    CHECK(std::cmp_equal(queued(garage, gun.sound), gun.rounds));
    CHECK(garage.ride(id).action == VehicleAction::NONE);

    Garage stopped;
    const ObjectId other = stopped.board(gun.kind);
    stopped.fire();
    stopped.run(other, 20);
    stopped.fire();
    CHECK(stopped.ride(other).action == VehicleAction::NONE);
    const std::size_t rounds = queued(stopped, gun.sound);
    stopped.run(other, 50);
    CHECK(queued(stopped, gun.sound) == rounds);
}

TEST_CASE("a bullet hurts the worm in its way", "[vehicles]") {
    Garage garage;
    garage.entity(garage.worm_id(2, 1)).y = px(MEADOW - 22);
    garage.board(VehicleKind::SNIPER_RIFLE);
    garage.fire();
    CHECK(queued(garage, BtSound::SNIPER_SHOT) == 1);
    CHECK(garage.health(2) <= 80);
    CHECK(garage.health(2) >= 40);
    CHECK(garage.health(1) == 100);
}

TEST_CASE("the Dubstep Gun plays its tune to its end, and all dance to it", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::DUBSTEP_GUN);
    CHECK(dance_hop(garage.state) == 0);
    garage.fire();
    std::int32_t highest = 0;
    for (std::int32_t at = 0; at < 200; ++at) {
        garage.run(id, 1);
        highest = std::max(highest, dance_hop(garage.state));
    }

    CHECK(highest >= 4);
    CHECK(garage.ride(id).beam > 0);
    // Fire does not stop it.
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::BURST);
    garage.run(id, 600);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(queued(garage, BtSound::DUBSTEP_BEAT) > 60);
    CHECK(dance_hop(garage.state) == 0);
    garage.state.setup.bt.vehicles = {};
    CHECK(dance_hop(garage.state) == 0);

    // Land stops the beat.
    Garage walled;
    walled.solid(400, 0, 420, MEADOW);
    const ObjectId other = walled.board(VehicleKind::DUBSTEP_GUN);
    walled.fire();
    walled.run(other, 60);
    CHECK(walled.ride(other).beam < 120);
}

TEST_CASE("the Mech slams the ground before it", "[vehicles]") {
    Garage garage;
    garage.entity(garage.worm_id(2, 1)).x = px(350);
    const ObjectId id = garage.board(VehicleKind::MECH);
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::SLAM);
    CHECK(queued(garage, BtSound::MECH_SWING) == 1);
    // It neither walks nor jumps while it does.
    garage.jump();
    CHECK(garage.ride(id).crouch == 0);
    garage.run(id, 14, RIGHT);
    CHECK(garage.body_of(id).x == px(300));
    CHECK(garage.health(2) < 100);
    garage.run(id, 20);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(garage.ride(id).health == traits_of(VehicleKind::MECH).health);
}

TEST_CASE("the Mech pounds the ground from the air", "[vehicles]") {
    Garage garage;
    garage.entity(garage.worm_id(2, 1)).x = px(300);
    const ObjectId id = garage.board(VehicleKind::MECH);
    garage.body_of(id).y = px(150);
    garage.run(id, 2);
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::POUND);
    garage.run(id, 100);
    CHECK(garage.health(2) < 100);
    CHECK(garage.ride(id).action == VehicleAction::NONE);

    // Over a pit with no bottom it gives up in the end.
    Garage pit;
    pit.state.landscape.mask = testing::empty_mask(testing::FIELD_WIDTH, testing::FIELD_HEIGHT);
    pit.state.data.frame.water_level = 5000;
    pit.state.world.water.water_level = 5000;
    pit.state.data.frame.lowest_spawn_y = 5000;
    pit.state.settings.max_speed = px(8).raw();
    const ObjectId falling = pit.board(VehicleKind::MECH);
    pit.body_of(falling).y = px(-1000);
    pit.body_of(falling).resting = 0;
    pit.run(falling, 1);
    pit.fire();
    REQUIRE(pit.ride(falling).action == VehicleAction::POUND);
    pit.run(falling, 260);
    CHECK(pit.ride(falling).action == VehicleAction::NONE);
}

TEST_CASE("the Drillboat bores through the land where its drill points", "[vehicles]") {
    Garage garage;
    garage.solid(500, MEADOW - 200, SHORE, MEADOW);
    garage.entity(garage.worm_id(2, 1)).x = px(560);
    garage.entity(garage.worm_id(2, 1)).y = px(MEADOW - 22);
    const ObjectId id = garage.board(VehicleKind::DRILL_BOAT, 420);
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::DRILL);
    CHECK(held(garage, BtSound::BOAT_DRILL) == 1);
    garage.run(id, 150);
    CHECK_FALSE(garage.events.told<LandBored>().empty());
    CHECK_FALSE(garage.land(510, MEADOW - 20));
    CHECK(garage.ride(id).boring > 0);
    CHECK(garage.body_of(id).x > px(500));
    CHECK(garage.health(2) == 70);
    // No jumping in there; turning round it leans the other way.
    garage.jump();
    CHECK(garage.ride(id).crouch == 0);
    garage.run(id, 20, DOWN);
    CHECK(garage.ride(id).heading > 0);
    garage.run(id, 2, LEFT);
    CHECK(garage.ride(id).facing == -1);
    garage.run(id, 40, UP);
    CHECK(garage.ride(id).heading < 0);
    garage.run(id, 200);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(garage.ride(id).heading == 0);

    // Land nothing destroys stays, and Fire ends it early.
    Garage hard;
    hard.solid(500, MEADOW - 200, SHORE, MEADOW);
    hard.state.landscape.indestructible = true;
    const ObjectId other = hard.board(VehicleKind::DRILL_BOAT, 420);
    hard.fire();
    hard.run(other, 80);
    CHECK(hard.land(510, MEADOW - 20));
    hard.fire();
    CHECK(hard.ride(other).action == VehicleAction::NONE);
}

TEST_CASE("the Rocket Car shoots up, strikes what is about it once and turns over", "[vehicles]") {
    Garage garage;
    garage.entity(garage.worm_id(2, 1)).x = px(320);
    const ObjectId id = garage.board(VehicleKind::ROCKET_CAR);
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::FLIP);
    CHECK(queued(garage, BtSound::CAR_BOOST) == 1);
    garage.run(id, 12);
    CHECK(garage.body_of(id).y < px(MEADOW - 100));
    CHECK(garage.health(2) == 55);
    garage.fire();
    CHECK(garage.ride(id).action == VehicleAction::FLIP);
    garage.run(id, FLIP_FRAMES);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(garage.health(2) == 55);
}

TEST_CASE("a hit costs a vehicle its health and the worm inside half as much", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::TANK);
    hit(garage, id, PushKind::GUNFIRE, 20, 0x20000);
    CHECK(garage.ride(id).health == traits_of(VehicleKind::TANK).health - 20);
    CHECK(garage.health(1) == 90);
    hit(garage, id, PushKind::FIRE, 0);
    CHECK(garage.ride(id).health == traits_of(VehicleKind::TANK).health - 20);
    garage.run(id, 3);
    CHECK(garage.body_of(id).x > px(300));

    // An axe takes its share, the Chainsaw its fixed cut.
    Garage axe;
    const ObjectId mech = axe.park(VehicleKind::MECH, 300);
    hit(axe, mech, PushKind::AXE, 50);
    CHECK(axe.ride(mech).health == traits_of(VehicleKind::MECH).health / 2);
    hit(axe, mech, PushKind::AXE, 10 | FLAT_DAMAGE);
    CHECK(axe.ride(mech).health == traits_of(VehicleKind::MECH).health / 2 - 10);

    // A worm at a gun takes its own hits, not the gun's.
    Garage gun;
    const ObjectId mortar = gun.board(VehicleKind::MORTAR);
    hit(gun, mortar, PushKind::GUNFIRE, 20);
    CHECK(gun.ride(mortar).health == 30);
    CHECK(gun.health(1) == 100);
}

TEST_CASE("its health gone a vehicle throws its worm out, burns and blows up", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::HELICOPTER);
    garage.entity(garage.worm_id(2, 1)).x = px(330);
    hit(garage, id, PushKind::GUNFIRE, 90);
    CHECK(garage.ride(id).wrecked == 150);
    CHECK(garage.ride(id).wrecked_by == 2);
    CHECK_FALSE(occupied(garage.ride(id)));
    CHECK(garage.state_of_worm(1) == WormState::FLYING);
    // Nothing more hurts it, and no worm climbs in.
    hit(garage, id, PushKind::GUNFIRE, 10);
    CHECK(garage.ride(id).wrecked == 150);
    garage.run(id, 149);
    CHECK_FALSE(garage.gone(id));
    CHECK_FALSE(garage.events.told<FireSmoked>().empty());
    garage.run(id, 1);
    CHECK(garage.gone(id));
    CHECK(garage.health(2) < 100);
}

TEST_CASE("an explosion by a vehicle hurts it, not its worm by itself", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::ROCKET_CAR);
    blast(garage, 330, MEADOW - 10, 50);
    const std::int32_t lost = traits_of(VehicleKind::ROCKET_CAR).health - garage.ride(id).health;
    CHECK(lost > 0);
    CHECK(100 - garage.health(1) == (lost + 1) / 2);

    // One of its own spares it.
    Garage own;
    const ObjectId other = own.park(VehicleKind::ROCKET_CAR, 300);
    own.ride(other).own_blast = 1;
    blast(own, 330, MEADOW - 10, 50);
    hit(own, other, PushKind::GUNFIRE, 30);
    CHECK(own.ride(other).health == traits_of(VehicleKind::ROCKET_CAR).health);
}

TEST_CASE("its worm dead or thrown off, a vehicle is empty and its attack over", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MACHINE_GUN);
    garage.fire();
    garage.run(id, 10);
    garage.worm(1, 1).entity.block.state = 101;
    garage.run(id, 1);
    CHECK_FALSE(occupied(garage.ride(id)));
    CHECK(garage.ride(id).action == VehicleAction::NONE);

    // A vehicle that is lost ends the attack too, and the turn's end stops it.
    Garage lost;
    const ObjectId other = lost.board(VehicleKind::HELICOPTER);
    lost.fire();
    lost.run(other, 3);
    lost.worm(1, 1).block.has_turn = 0;
    lost.run(other, 1);
    CHECK(lost.ride(other).action == VehicleAction::NONE);

    Garage drilling;
    const ObjectId boat = drilling.board(VehicleKind::DRILL_BOAT);
    drilling.fire();
    drilling.run(boat, 3);
    hit(drilling, boat, PushKind::GUNFIRE, 200);
    CHECK_FALSE(occupied(drilling.ride(boat)));
    CHECK(drilling.ride(boat).action == VehicleAction::NONE);
}

TEST_CASE("a Black Hole swallows a vehicle whole and spits its worm out", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MECH);
    garage.call(id, [](auto& object, MatchDelivery& delivery) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Vehicle>) {
            swallow_vehicle(object, delivery);
        }
    });
    CHECK(garage.gone(id));
    CHECK(garage.state_of_worm(1) == WormState::FLYING);
    CHECK(garage.health(1) == 100);
}

TEST_CASE("out of its tunnel the Drillboat is as big as it was", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.park(VehicleKind::DRILL_BOAT, 300);
    const std::uint32_t whole = garage.body_of(id).shape;
    garage.body_of(id).shape = BORING_SHAPE;
    garage.run(id, 2);
    CHECK(garage.body_of(id).shape == whole);
}

TEST_CASE("a vehicle takes the messages every entity does, and none to be drawn", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.park(VehicleKind::TANK, 300);
    const EntityBlock before = garage.body_of(id);
    garage.deliver(id, Message{.id = MessageId::RENDER});
    garage.deliver(id, Message{.id = MessageId::JUMP});
    CHECK(garage.body_of(id).x == before.x);
    CHECK(garage.body_of(id).y == before.y);
    CHECK(garage.ride(id).health == traits_of(VehicleKind::TANK).health);
}

TEST_CASE("a vehicle's width is told for the blows that reach its side", "[vehicles]") {
    Garage garage;
    const ObjectId id = garage.park(VehicleKind::TANK, 300);
    CHECK(vehicle_half_width(garage.state, id) == 52);
    CHECK(vehicle_half_width(garage.state, garage.worm_id(1, 1)) == 0);
    CHECK(vehicle_half_width(garage.state, NO_OBJECT) == 0);
    CHECK(with_vehicles(garage.state, layer_bit(Layer::OIL_DRUMS)) ==
          (layer_bit(Layer::OIL_DRUMS) | layer_bit(Layer::VEHICLES)));
    CHECK(with_vehicles(garage.state, layer_bit(Layer::MINES)) == layer_bit(Layer::MINES));
    garage.state.setup.bt.vehicles = {};
    CHECK(with_vehicles(garage.state, layer_bit(Layer::OIL_DRUMS)) == layer_bit(Layer::OIL_DRUMS));
}
