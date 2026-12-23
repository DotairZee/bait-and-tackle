// SPDX-License-Identifier: GPL-3.0-or-later
// A worm in one of Bait & Tackle's vehicles or at a mounted gun: which one it
// climbs into and when, how it gets out, what its keys and its weapons do
// meanwhile, and what the hits of one attack with a vehicle add up to.
#include <match/send.hh>
#include <objects/mine.hh>
#include <weapons/gunfire.hh>
#include <weapons/melee.hh>
#include <world/entities.hh>
#include <world/explosions.hh>
#include <worms/worm.hh>
#include <worms/worm_riding.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/checksum/match_checksum.hh>
#include <wh/sim/events/cursor.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/vehicles.hh>

#include <support/bt_field.hh>
#include <support/garage.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>
#include <support/synthetic_match.hh>
#include <support/test_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

using namespace wh::sim;
using testing::Garage;
using testing::MEADOW;
using testing::px;
using testing::queued;
using wh::ids::BtSound;

namespace {

// Team 1's worm with its middle at (x, y).
Worm& worm_at(Garage& garage, std::int32_t x, std::int32_t y = MEADOW - 14) {
    EntityBlock& entity = garage.entity(garage.worm_id(1, 1));
    entity.x = px(x);
    entity.y = px(y);
    return garage.worm(1, 1);
}

void team_key(Garage& garage, MessageId id) {
    garage.deliver(garage.teams[0], Message{.id = id, .payload = payload_of({1}), .size = PAYLOAD_SIZE});
}

void push_worm(Garage& garage, std::uint32_t team, std::int32_t damage) {
    const ObjectId id = garage.worm_id(team, 1);
    garage.with_delivery([&](MatchDelivery& delivery) {
        send_to(delivery, id, Push{.kind = PushKind::GUNFIRE, .damage = damage, .team = 1});
    });
    garage.worm(team, 1).block.struck_this_frame = 0;
}

}  // namespace

TEST_CASE("a worm climbs into the vehicle nearest to it, one it faces first", "[riding]") {
    Garage garage;
    Worm& worm = worm_at(garage, 400);
    CHECK(vehicle_in_reach(garage.state, worm) == NO_OBJECT);
    const ObjectId behind = garage.park(VehicleKind::MECH, 370);
    CHECK(vehicle_in_reach(garage.state, worm) == behind);
    const ObjectId ahead = garage.park(VehicleKind::MECH, 450);
    CHECK(vehicle_in_reach(garage.state, worm) == ahead);
    worm.block.facing = -1;
    CHECK(vehicle_in_reach(garage.state, worm) == behind);

    // Out of reach, above or beside it.
    worm_at(garage, 400, MEADOW - 140);
    CHECK(vehicle_in_reach(garage.state, worm) == NO_OBJECT);
    worm_at(garage, 600);
    CHECK(vehicle_in_reach(garage.state, worm) == NO_OBJECT);

    // Nor one that burns, comes down or sinks.
    worm_at(garage, 370);
    garage.ride(behind).wrecked = 10;
    garage.body_of(ahead).x = px(1100);
    CHECK(vehicle_in_reach(garage.state, worm) == NO_OBJECT);
    garage.ride(behind).wrecked = 0;
    garage.ride(behind).parachute = 1;
    CHECK(vehicle_in_reach(garage.state, worm) == NO_OBJECT);
    garage.ride(behind).parachute = 0;
    garage.body_of(behind).drowned = 1;
    CHECK(vehicle_in_reach(garage.state, worm) == NO_OBJECT);
}

TEST_CASE("a worm climbs in in its turn, on its feet and before it has fired", "[riding]") {
    Garage garage;
    const Worm& worm = worm_at(garage, 300);
    CHECK(may_climb_in(garage.state, worm));
    const auto stopped_by = [&](auto change) {
        Garage other;
        Worm& same = worm_at(other, 300);
        change(other, same);
        return !may_climb_in(other.state, same);
    };
    CHECK(stopped_by([](Garage&, Worm& other) { other.block.has_turn = 0; }));
    CHECK(stopped_by([](Garage&, Worm& other) { other.block.active = 0; }));
    CHECK(stopped_by([](Garage&, Worm& other) { other.block.shots = 1; }));
    CHECK(stopped_by([](Garage&, Worm& other) { other.block.repeat_count = 1; }));
    CHECK(stopped_by([](Garage&, Worm& other) { other.block.rope_flying = 1; }));
    CHECK(stopped_by([](Garage& other, Worm&) { other.record(1, 1).health = 0; }));
    CHECK(stopped_by([](Garage& other, Worm&) { other.record(1, 1).turn_running = 1; }));
    CHECK(stopped_by([](Garage&, Worm& other) {
        other.entity.block.state = static_cast<std::uint32_t>(std::to_underlying(WormState::FLYING));
    }));
}

TEST_CASE("the key takes the worm into a vehicle and out again", "[riding]") {
    Garage garage;
    const ObjectId id = garage.park(VehicleKind::TANK, 300);
    worm_at(garage, 300);
    team_key(garage, MessageId::CLIMB_IN);
    REQUIRE(garage.state_of_worm(1) == WormState::RIDING);
    CHECK(vehicle_of(garage.state, garage.worm(1, 1)) == id);
    CHECK(worm_in(garage.state, garage.ride(id)) == &garage.worm(1, 1));
    CHECK(garage.entity(garage.worm_id(1, 1)).layer == Layer::RIDING_WORMS);
    CHECK(garage.entity(garage.worm_id(1, 1)).targetable == 0);
    CHECK(queued(garage, BtSound::VEHICLE_HATCH) == 1);
    // What the cursor aims is put away.
    CHECK(garage.events.told<CursorReleased>().size() == 1);

    team_key(garage, MessageId::CLIMB_IN);
    CHECK(garage.state_of_worm(1) == WormState::IDLE);
    CHECK_FALSE(occupied(garage.ride(id)));
    CHECK(garage.entity(garage.worm_id(1, 1)).targetable == 1);
    CHECK(vehicle_of(garage.state, garage.worm(1, 1)) == NO_OBJECT);

    // Nothing near, a match without vehicles, or another's turn: nothing.
    worm_at(garage, 700);
    team_key(garage, MessageId::CLIMB_IN);
    CHECK(garage.state_of_worm(1) == WormState::IDLE);
    worm_at(garage, 300);
    garage.state.setup.bt.vehicles = {};
    team_key(garage, MessageId::CLIMB_IN);
    CHECK(garage.state_of_worm(1) == WormState::IDLE);
}

TEST_CASE("a worm keeps its seat while it is not its turn", "[riding]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::HELICOPTER);
    garage.worm(1, 1).block.active = 0;
    garage.climb();
    garage.fire();
    garage.jump();
    CHECK(garage.state_of_worm(1) == WormState::RIDING);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
}

TEST_CASE("out of a vehicle the weapon in hand aims with the cursor again", "[riding][team]") {
    Garage garage;
    garage.park(VehicleKind::MECH, 300);
    worm_at(garage, 300);
    garage.team(1).block.weapon = Weapon::AIR_STRIKE;
    garage.team(1).transient.weapon_traits.aims_at_point = 1;
    team_key(garage, MessageId::CLIMB_IN);
    REQUIRE(garage.state_of_worm(1) == WormState::RIDING);
    CHECK(garage.events.told<CursorTaken>().empty());
    team_key(garage, MessageId::CLIMB_IN);
    CHECK(garage.events.told<CursorTaken>().size() == 1);
}

TEST_CASE("a worm at a mounted gun stands in the open, one in a vehicle does not", "[riding]") {
    Garage garage;
    garage.board(VehicleKind::MACHINE_GUN);
    CHECK(garage.entity(garage.worm_id(1, 1)).layer == Layer::STANDING_WORMS);
    CHECK(garage.entity(garage.worm_id(1, 1)).targetable == 1);
    CHECK(queued(garage, BtSound::VEHICLE_HATCH) == 0);
    push_worm(garage, 1, 20);
    CHECK(garage.health(1) == 80);

    Garage inside;
    inside.board(VehicleKind::TANK);
    push_worm(inside, 1, 20);
    CHECK(inside.health(1) == 100);
    CHECK(inside.state_of_worm(1) == WormState::RIDING);
}

TEST_CASE("a worm throws whoever has the vehicle out of it", "[riding]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::HELICOPTER);
    garage.worm(1, 1).block.has_turn = 0;
    garage.worm(1, 1).block.active = 0;
    garage.give_turn(2);
    garage.entity(garage.worm_id(2, 1)).x = px(300);
    garage.entity(garage.worm_id(2, 1)).y = garage.body_of(id).y;
    garage.worm(2, 1).block.saved_collides_with = layer_bit(Layer::LANDSCAPE);
    garage.climb(2);
    CHECK(garage.state_of_worm(2) == WormState::RIDING);
    CHECK(garage.ride(id).team == 2);
    CHECK(garage.state_of_worm(1) == WormState::FLYING);
    CHECK(garage.entity(garage.worm_id(1, 1)).speed_y.raw() < 0);

    // Its last worm is gone from the match: the seat is free.
    Garage other;
    const ObjectId left = other.park(VehicleKind::TANK, 300);
    other.ride(left).team = 5;
    other.ride(left).worm = 3;
    worm_at(other, 300);
    other.climb();
    CHECK(other.ride(left).team == 1);
}

TEST_CASE("a shot begun ends with the worm's getting out, and its attack with it", "[riding]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::DRILL_BOAT);
    garage.fire();
    garage.run(id, 3);
    CHECK(garage.worm(1, 1).block.shots == 1);
    CHECK(garage.record(1, 1).turn_running == 1);
    garage.climb();
    CHECK(garage.state_of_worm(1) == WormState::IDLE);
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(garage.worm(1, 1).block.shots == 0);
    CHECK(garage.record(1, 1).turn_running == 0);
    // Then the retreat runs, and no vehicle fires any more.
    CHECK(garage.manager().turn.retreat_active == 1);
}

TEST_CASE("a vehicle's gun waits for the worm's turn, its health and the end of a shot", "[riding]") {
    const auto fires = [](auto change) {
        Garage garage;
        const ObjectId id = garage.board(VehicleKind::TANK);
        change(garage);
        bool started = false;
        garage.call(garage.worm_id(1, 1), [&](auto& object, MatchDelivery& delivery) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                started = start_mounted_shot(object, garage.ride(id).kind, 1, true, delivery);
            }
        });
        return started;
    };
    CHECK(fires([](Garage&) {}));
    CHECK_FALSE(fires([](Garage& garage) { garage.worm(1, 1).block.has_turn = 0; }));
    CHECK_FALSE(fires([](Garage& garage) { garage.worm(1, 1).block.active = 0; }));
    CHECK_FALSE(fires([](Garage& garage) { garage.record(1, 1).health = 0; }));
    CHECK_FALSE(fires([](Garage& garage) { garage.record(1, 1).turn_running = 1; }));
    CHECK_FALSE(fires([](Garage& garage) { garage.worm(1, 1).block.shots = 1; }));
    CHECK_FALSE(fires([](Garage& garage) { garage.state.setup.bt.on = false; }));
    CHECK_FALSE(fires([](Garage& garage) { garage.manager().turn.retreat_active = 1; }));
}

TEST_CASE("one attack with a vehicle hurts a worm so much and no more", "[riding]") {
    Garage garage;
    garage.state.bt.mounted_most = mounted_most(VehicleKind::MACHINE_GUN);
    push_worm(garage, 2, 50);
    CHECK(garage.health(2) == 50);
    push_worm(garage, 2, 50);
    CHECK(garage.health(2) == 25);
    push_worm(garage, 2, 50);
    CHECK(garage.health(2) == 25);
    forget_mounted_hits(garage.state);
    push_worm(garage, 2, 10);
    CHECK(garage.health(2) == 15);

    CHECK(mounted_most(VehicleKind::TANK) == 96);
    CHECK(mounted_most(VehicleKind::HELICOPTER) == 50);
    CHECK(mounted_most(VehicleKind::DRILL_BOAT) == 60);
    CHECK(mounted_most(VehicleKind::ROCKET_CAR) == 45);
    CHECK(mounted_most(VehicleKind::MORTAR) == 90);
    CHECK(mounted_most(VehicleKind::DUBSTEP_GUN) == 70);
    CHECK(mounted_most(VehicleKind::MECH) == 0);
}

TEST_CASE("what an attack with a vehicle has done so far is in the match's checksum", "[riding][checksum]") {
    Garage garage;
    const std::uint32_t before = match_checksum(garage.state);
    garage.state.bt.mounted_most = 50;
    const std::uint32_t begun = match_checksum(garage.state);
    CHECK(begun != before);
    garage.state.bt.mounted_hurt.at(1).at(0) = 7;
    CHECK(match_checksum(garage.state) != begun);
}

TEST_CASE("the turn's end stops the shot, and the worm stays in its seat", "[riding]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::MACHINE_GUN);
    garage.fire();
    garage.run(id, 5);
    garage.deliver(garage.worm_id(1, 1),
                   Message{.id = MessageId::TURN_ENDS, .payload = payload_of({1, 1}), .size = PAYLOAD_SIZE});
    CHECK(garage.ride(id).action == VehicleAction::NONE);
    CHECK(garage.state_of_worm(1) == WormState::RIDING);
    CHECK(garage.state.bt.mounted_most == 0);
}

TEST_CASE("each frame a worm's keys drive its vehicle, and one that dies climbs out", "[riding]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::ROCKET_CAR);
    const auto frame_of_worm = [&] { garage.deliver(garage.worm_id(1, 1), Message{.id = MessageId::FRAME}); };
    garage.worm(1, 1).block.left_held = 1;
    frame_of_worm();
    CHECK(garage.ride(id).steer == -1);
    CHECK(garage.state_of_worm(1) == WormState::RIDING);
    garage.worm(1, 1).block.has_turn = 0;
    frame_of_worm();
    CHECK(garage.state_of_worm(1) == WormState::RIDING);

    // The keys by the worm's own messages.
    garage.worm(1, 1).block.has_turn = 1;
    garage.deliver(garage.worm_id(1, 1),
                   Message{.id = MessageId::JUMP, .payload = payload_of({1}), .size = PAYLOAD_SIZE});
    CHECK(garage.ride(id).crouch > 0);
    garage.deliver(garage.worm_id(1, 1),
                   Message{.id = MessageId::FIRE, .payload = payload_of({1}), .size = PAYLOAD_SIZE});
    CHECK(garage.ride(id).action == VehicleAction::FLIP);

    garage.record(1, 1).health = 0;
    frame_of_worm();
    CHECK(garage.state_of_worm(1) != WormState::RIDING);
    CHECK_FALSE(occupied(garage.ride(id)));
}

TEST_CASE("what is in a vehicle counts as its worm's, and a wreck as its wrecker's", "[riding][entities]") {
    Garage garage;
    const ObjectId id = garage.board(VehicleKind::TANK);
    CHECK(owner_team(garage.state, id) == 1);
    garage.climb();
    CHECK(owner_team(garage.state, id) == 0);
    garage.ride(id).wrecked_by = 2;
    CHECK(owner_team(garage.state, id) == 2);
    // It lies as solid as an oil drum.
    std::int32_t answer = -1;
    garage.with_delivery(
        [&](MatchDelivery& delivery) { answer = respond_to_hit(delivery, id, garage.worm_id(2, 1), HitSide::LEFT); });
    CHECK(answer == 0);
    CHECK(garage.hit(id, garage.landscape, HitSide::LEFT));
}

TEST_CASE("bullets and blows reach a vehicle at its side", "[riding][gunfire][melee]") {
    Garage garage;
    const ObjectId id = garage.park(VehicleKind::TANK, 400);
    const std::int32_t y = garage.body_of(id).y.whole();
    CHECK(ray_to_entity(garage.state, garage.worm_id(1, 1), 300, y + 20, 0x10000, 0, 500,
                        layer_bit(Layer::OIL_DRUMS)) == 100);
    garage.call(garage.worm_id(1, 1), [&](auto&, MatchDelivery& delivery) {
        CHECK(strike(delivery, Strike{.x = px(345),
                                      .y = px(y),
                                      .reach_x = px(12).raw(),
                                      .reach_y = px(12).raw(),
                                      .damage = 25,
                                      .kind = PushKind::GUNFIRE,
                                      .layers = layer_bit(Layer::OIL_DRUMS),
                                      .at_rest_only = true,
                                      .hit_sound = std::nullopt}));
    });
    CHECK(garage.ride(id).health == traits_of(VehicleKind::TANK).health - 25);
}
