// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons from Worms W.M.D as its matches build them: the
// Drone, the chains of the Tasty Worm Lick and the Worm Stinger and the W1
// Rocket; and what its versions of the Uzi, the Holy Hand Grenade and the Sheep
// do: the Luzi's bolts that bounce, the mines thrown out and the shocks.
#include <manager/crate_drop.hh>
#include <objects/crate.hh>
#include <objects/mine.hh>
#include <weapons/chain.hh>
#include <weapons/drone.hh>
#include <weapons/gunfire.hh>
#include <weapons/luzi.hh>
#include <weapons/projectile.hh>
#include <weapons/shocks.hh>
#include <weapons/sky_drops.hh>
#include <weapons/struck_worms.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <worms/worm.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/teams.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/fire.hh>
#include <wh/sim/state/mine.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/vehicle.hh>

#include <support/bt_field.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <variant>
#include <vector>

using namespace wh::sim;
using testing::blasts_of;
using testing::end_turn;
using testing::Field;
using testing::GROUND;
using testing::in_play;
using testing::next_turn;
using testing::pointed_at;
using testing::push;
using testing::queued;
using testing::weapon_of;
using wh::ids::BtSound;
using wh::ids::BtSprite;
using wh::math::Fixed;
using wh::sim::testing::px;

namespace {

ObjectId let_go(Field& field, Weapon kind, const LaunchParams& launch) {
    const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(kind)).shots, launch);
    REQUIRE(id != NO_OBJECT);
    return id;
}

void key(Field& field, ObjectId id, MessageId which) {
    field.deliver(id, Message{.id = which, .payload = payload_of({1}), .size = PAYLOAD_SIZE});
}

void frames(Field& field, ObjectId id, std::int32_t count) {
    for (std::int32_t frame = 0; frame < count && !field.gone(id); ++frame) {
        field.frame(id);
    }
}

template <typename Kind>
std::vector<const Kind*> all(const Field& field) {
    std::vector<const Kind*> found;
    for (const auto& node : field.state.objects) {
        if (const auto* const kind = std::get_if<Kind>(&node.kind); kind != nullptr && !node.removed) {
            found.push_back(kind);
        }
    }

    return found;
}

GunSettings luzi() {
    GunSettings gun{};
    gun.pellets = 1;
    gun.layers = 0x421C7E | BULLETS_BOUNCE;
    gun.damage = 5;
    gun.range = 1000;
    return gun;
}

// A bolt of the Luzi let go.
ObjectId bolt_of(Field& field, const LaunchParams& shot) {
    const GunSettings gun = luzi();
    field.call(field.worm_id(1, 1), [&](auto&, MatchDelivery& delivery) { fire_luzi(delivery, gun, shot); });
    for (const ObjectId id : field.shots()) {
        if (field.flight(id) == Flight::LUZI) {
            return id;
        }
    }

    return NO_OBJECT;
}

// The sparks where it bounced.
std::size_t sparks(Field& field) {
    return static_cast<std::size_t>(std::ranges::count_if(field.shots(), [&](ObjectId id) {
        return field.block(id).shot.sprite == std::to_underlying(BtSprite::LUZI_SPARK);
    }));
}

// Every shot of a kind goes on a frame, oldest first.
void all_frames(Field& field, std::int32_t count) {
    for (std::int32_t frame = 0; frame < count; ++frame) {
        for (const ObjectId id : field.shots()) {
            if (!field.gone(id)) {
                field.frame(id);
            }
        }
    }
}

LaunchParams aimed(std::int32_t x, std::int32_t y, std::int32_t dx, std::int32_t dy) {
    LaunchParams launch = Field::launch_at(x, y);
    launch.speed_x = px(dx);
    launch.speed_y = px(dy);
    return launch;
}

}  // namespace

// ---- the Drone ----

TEST_CASE("the Drone flies by its worm's keys and hurts nobody", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = let_go(field, Weapon::DRONE, Field::launch_at(250, 100));
    CHECK(field.flight(id) == Flight::DRONE);
    field.frame(id);
    EntityBlock& entity = field.projectile(id).entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    key(field, id, MessageId::STEER_RIGHT);
    CHECK(entity.speed_x > Fixed{});
    CHECK(field.block(id).direction == 1);
    for (std::int32_t press = 0; press < 100; ++press) {
        key(field, id, MessageId::STEER_LEFT);
    }

    CHECK(entity.speed_x == px(-4));
    CHECK(field.block(id).direction == -1);
    for (std::int32_t press = 0; press < 10; ++press) {
        field.fire_key(id);
    }

    CHECK(entity.speed_y == px(-4));

    // Its rotor stops in the water.
    CHECK(entity.gravity_scale < px(1));
    entity.drowned = 1;
    field.frame(id);
    CHECK(entity.gravity_scale == px(1));
}

TEST_CASE("the Drone falls after eight seconds and is gone where it comes down", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = let_go(field, Weapon::DRONE, Field::launch_at(250, 100));
    std::int32_t flown = 0;
    while (field.flight(id) == Flight::DRONE && flown < 1000) {
        field.frame(id);
        ++flown;
    }

    CHECK(flown >= DRONE_FLIES_MS / 20);
    CHECK(flown <= (DRONE_FLIES_MS / 20) + 3);
    CHECK(field.flight(id) == Flight::DRONE_FALLING);
    CHECK(field.block(id).phase == WalkPhase::WALKING);
    CHECK(queued(field, BtSound::BATTERY_ZAP) == 1);

    // Its keys do nothing any more, and it keeps falling until it touches land.
    EntityBlock& entity = field.projectile(id).entity.block;
    const Fixed across = entity.speed_x;
    key(field, id, MessageId::STEER_RIGHT);
    CHECK(entity.speed_x == across);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field).empty());

    // One that no team let go tells no team of its flight.
    LaunchParams nobody = Field::launch_at(250, 100);
    nobody.team = 0;
    const ObjectId other = let_go(field, Weapon::DRONE, nobody);
    field.frame(other);
    CHECK(field.block(other).phase == WalkPhase::FLYING);
}

// ---- the chains ----

TEST_CASE("the Tasty Worm Lick lets go six balls, each on a cord to the last", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    field.state.bt.licked.at(1).at(0) = 7;
    const ObjectId first = let_go(field, Weapon::TASTY_WORM_LICK, aimed(100, 60, 4, -4));
    CHECK(queued(field, BtSound::TONGUE_LASH) == 1);
    CHECK(is_lick_ball(field.block(first).shot));
    CHECK(chain_ahead(field.state, field.block(first)) == NO_OBJECT);
    field.frame(first);
    // Each lick takes its own share of a worm.
    CHECK(field.state.bt.licked.at(1).at(0) == 0);
    CHECK(field.shots().size() == 1);
    frames(field, first, CHAIN_GAP_FRAMES);
    CHECK(field.shots().size() == 2);
    CHECK(chain_let_go(field.block(first)));
    all_frames(field, (LICK_BALLS + 1) * CHAIN_GAP_FRAMES);
    const std::vector<ObjectId> balls = field.shots();
    REQUIRE(balls.size() == static_cast<std::size_t>(LICK_BALLS));
    CHECK(queued(field, BtSound::TONGUE_LASH) == 1);
    for (std::size_t ball = 1; ball < balls.size(); ++ball) {
        CAPTURE(ball);
        CHECK(chain_ahead(field.state, field.block(balls[ball])) == balls[ball - 1]);
        CHECK(field.block(balls[ball]).launch.x == px(100));
        CHECK(field.block(balls[ball]).shot.explosion_size == LICK_BLAST);
    }

    // Where one sinks, the cord parts.
    field.projectile(balls[2]).entity.block.drowned = 1;
    CHECK(chain_ahead(field.state, field.block(balls[3])) == NO_OBJECT);
    CHECK(chain_ahead(field.state, field.block(balls[2])) == balls[1]);
}

TEST_CASE("a chain keeps nothing of how the match's objects are numbered, and knows its own from another",
          "[wmd weapons][bt weapons]") {
    // An instant replay numbers the objects anew, and a recording played back
    // has none: what the shots keep goes into the checksum of both.
    Field field = in_play();
    Field later = in_play();
    later.state.objects.remove(let_go(later, Weapon::DRONE, aimed(100, 60, 4, -4)));
    for (Field* const each : {&field, &later}) {
        frames(*each, let_go(*each, Weapon::WORM_STINGER, aimed(100, 60, 4, -4)), CHAIN_GAP_FRAMES + 1);
    }

    const std::vector<ObjectId> barbs = field.shots();
    const std::vector<ObjectId> renumbered = later.shots();
    REQUIRE(barbs.size() == 2);
    REQUIRE(renumbered.size() == 2);
    REQUIRE(barbs[1] != renumbered[1]);
    CHECK(field.block(barbs[1]).launch.target_x == later.block(renumbered[1]).launch.target_x);
    CHECK(field.block(barbs[1]).launch.target_y == later.block(renumbered[1]).launch.target_y);
    CHECK(chain_ahead(later.state, later.block(renumbered[1])) == renumbered[0]);

    // One launched in another frame is another chain.
    ++field.state.data.frame.frame;
    const ObjectId other = let_go(field, Weapon::WORM_STINGER, aimed(100, 60, 4, -4));
    frames(field, other, CHAIN_GAP_FRAMES + 1);
    CHECK(chain_ahead(field.state, field.block(field.shots().back())) == other);
    CHECK(chain_ahead(field.state, field.block(barbs[1])) == barbs[0]);
}

TEST_CASE("a fast chain lets go the next before the cord is too short", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId first = let_go(field, Weapon::WORM_STINGER, aimed(50, 60, 24, 0));
    field.projectile(first).entity.block.x = px(74);
    field.frame(first);
    CHECK(field.shots().size() == 2);
}

TEST_CASE("the cord pulls one that is too far behind, and no other", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId first = let_go(field, Weapon::TASTY_WORM_LICK, aimed(100, 60, 4, 0));
    frames(field, first, CHAIN_GAP_FRAMES);
    REQUIRE(field.shots().size() == 2);
    const ObjectId second = field.shots().back();
    field.frame(second);
    EntityBlock& ahead = field.projectile(first).entity.block;
    EntityBlock& behind = field.projectile(second).entity.block;
    const auto pulled = [&](std::int32_t gap) {
        behind.x = px(100);
        behind.y = px(60);
        behind.speed_x = px(4);
        behind.speed_y = {};
        ahead.x = px(100 + gap);
        ahead.y = px(60);
        ahead.speed_x = px(4);
        ahead.speed_y = {};
        field.call(second, [&](auto&, MatchDelivery& delivery) { chain_frame(field.projectile(second), delivery); });
        return behind.speed_x;
    };
    CHECK(pulled(CHAIN_CORD) == px(4));
    CHECK(pulled(CHAIN_CORD / 2) == px(4));
    // One that lies ahead slows it before it is there.
    field.projectile(first).entity.block.settle_hold = 1;
    CHECK(pulled(10) < px(3));
    CHECK(pulled(CHAIN_CORD) == px(4));
    field.projectile(first).entity.block.settle_hold = 0;
    CHECK(pulled(CHAIN_CORD + 5) > px(8));
    CHECK(pulled(CHAIN_CORD * 4) <= px(17));
}

TEST_CASE("the lick sticks to land, lies behind its first and goes off from first to last",
          "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId first = let_go(field, Weapon::TASTY_WORM_LICK, aimed(100, 150, 4, 0));
    all_frames(field, (LICK_BALLS + 1) * CHAIN_GAP_FRAMES);
    const std::vector<ObjectId> balls = field.shots();
    REQUIRE(balls.size() == static_cast<std::size_t>(LICK_BALLS));
    CHECK(field.block(first).shot.fuse_ms != LICK_FUSE_MS);
    CHECK(field.hit(first, field.landscape, HitSide::DOWN));
    CHECK(field.projectile(first).entity.block.settle_hold == 1);
    all_frames(field, 1);
    std::int32_t fuse = field.block(first).fuse_left_ms;
    CHECK(fuse <= LICK_FUSE_MS);
    CHECK(fuse > LICK_FUSE_MS - 100);
    for (std::size_t ball = 1; ball < balls.size(); ++ball) {
        CAPTURE(ball);
        const std::int32_t next = field.block(balls[ball]).fuse_left_ms;
        CHECK(next > fuse);
        CHECK(next <= fuse + LICK_GAP_MS);
        fuse = next;
    }

    // None of them flies through its first onto the other side.
    CHECK(field.projectile(balls[1]).entity.block.speed_x < px(4));

    set_shot_state(field.projectile(first).entity.block, ProjectileState::EXPLODING);
    field.frame(first);
    CHECK(field.gone(first));
    CHECK(blasts_of(field).size() == 1);
    CHECK_FALSE(field.state.bt.lick_bursts);
    // The next is held by nothing now, and goes on burning.
    field.frame(balls[1]);
    CHECK(chain_ahead(field.state, field.block(balls[1])) == NO_OBJECT);
    CHECK_FALSE(field.gone(balls[1]));
}

TEST_CASE("the balls of one lick take no more than 40 of a worm", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const WormBlock& worm = field.worm(2, 1).block;
    CHECK(licked_hit(field.state, worm, 99) == 99);
    field.state.bt.lick_bursts = true;
    CHECK(licked_hit(field.state, worm, 18) == 18);
    CHECK(licked_hit(field.state, worm, 18) == 18);
    CHECK(licked_hit(field.state, worm, 18) == LICK_MOST - 36);
    CHECK(licked_hit(field.state, worm, 18) == 0);
    CHECK(licked_hit(field.state, field.worm(1, 1).block, 18) == 18);
    field.state.bt.lick_bursts = false;

    // All six going off beside it.
    Field near = in_play();
    near.place_worm(2, 1, 250, GROUND - 1);
    ShotSet ball = weapon_settings<LaunchSettings>(weapon_of(Weapon::TASTY_WORM_LICK)).shots;
    ball.fragments[chain_fragment::LEFT] = 0;
    for (std::int32_t place = 0; place < LICK_BALLS; ++place) {
        ball.fragments[chain_fragment::PLACE] = place;
        const ObjectId id = near.drop(ball, Field::launch_at(250, GROUND - 3));
        REQUIRE(id != NO_OBJECT);
        set_shot_state(near.projectile(id).entity.block, ProjectileState::EXPLODING);
        near.frame(id);
    }

    CHECK(near.health(2) == 100 - LICK_MOST);
}

namespace {

// Four stingers lying in a row on the land from x = 100 on, 40 apart.
std::vector<ObjectId> lying_stingers(Field& field) {
    static_cast<void>(let_go(field, Weapon::WORM_STINGER, aimed(100, 150, 4, 0)));
    all_frames(field, STINGERS * CHAIN_GAP_FRAMES);
    const std::vector<ObjectId> stingers = field.shots();
    REQUIRE(stingers.size() == static_cast<std::size_t>(STINGERS));
    for (std::int32_t place = 0; const ObjectId id : stingers) {
        EntityBlock& entity = field.projectile(id).entity.block;
        entity.x = px(100 + (CHAIN_CORD * place++));
        entity.y = px(GROUND - 1);
        CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    }

    all_frames(field, 3);
    return stingers;
}

}  // namespace

TEST_CASE("the whole Worm Stinger goes off at the first worm near it, and stings each worm once",
          "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const std::vector<ObjectId> stingers = lying_stingers(field);
    for (const ObjectId id : stingers) {
        CHECK(field.flight(id) == Flight::STINGER_SET);
    }

    // It waits a second before it stings anybody. Two of them are as near.
    field.place_worm(2, 1, 100 + (CHAIN_CORD / 2), GROUND - 1);
    all_frames(field, STINGER_ARMS_FRAMES - 5);
    CHECK(field.health(2) == 100);
    CHECK(queued(field, BtSound::STING) == 0);
    all_frames(field, 6);
    CHECK(field.health(2) == 100 - STINGER_DAMAGE);
    CHECK(queued(field, BtSound::STING) == static_cast<std::size_t>(STINGERS));
    for (const ObjectId id : stingers) {
        CHECK(field.block(id).dig_frames > 0);
    }

    all_frames(field, STING_FRAMES);
    CHECK(field.shots().empty());
    CHECK(field.health(2) == 100 - STINGER_DAMAGE);
    CHECK(blasts_of(field).empty());
}

TEST_CASE("stingers wait for one still on its way, and each may be destroyed or drown", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const std::vector<ObjectId> stingers = lying_stingers(field);
    all_frames(field, STINGER_ARMS_FRAMES + 5);
    CHECK(field.shots().size() == static_cast<std::size_t>(STINGERS));
    push(field, stingers[0], 0);
    field.frame(stingers[0]);
    CHECK_FALSE(field.gone(stingers[0]));
    push(field, stingers[0], 1);
    field.frame(stingers[0]);
    CHECK(field.gone(stingers[0]));
    field.projectile(stingers[1]).entity.block.drowned = 1;
    field.frame(stingers[1]);
    CHECK(field.gone(stingers[1]));

    // The rest still sting, but not before all of them lie there.
    field.block(stingers[2]).shot.flight = Flight::STINGER;
    field.place_worm(2, 1, 100 + (CHAIN_CORD * 3), GROUND - 1);
    field.frame(stingers[3]);
    CHECK(field.health(2) == 100);
    field.block(stingers[2]).shot.flight = Flight::STINGER_SET;
    field.frame(stingers[3]);
    CHECK(field.health(2) == 100 - STINGER_DAMAGE);
}

// ---- the W1 Rocket ----

TEST_CASE("the W1 Rocket falls on its target after the turns its fuse setting gave it", "[wmd weapons][bt weapons]") {
    for (const auto& [fuse_ms, turns] : {std::pair{1000, 1}, std::pair{3000, 3}, std::pair{9000, 5}, std::pair{0, 1}}) {
        CAPTURE(fuse_ms);
        Field field = in_play();
        LaunchParams launch = Field::launch_at(250, 150);
        launch.fuse_ms = fuse_ms;
        const ObjectId id = field.drop(testing::dropped(Weapon::W1_ROCKET), launch);
        REQUIRE(id != NO_OBJECT);
        field.frame(id);
        CHECK(field.flight(id) == Flight::ROCKET_WAITING);
        CHECK(field.block(id).launch.team == 0);
        CHECK(rocket_turns_left(field.state, field.block(id)) == turns + (turns == ROCKET_MOST_TURNS ? 0 : 1));
        end_turn(field);
        field.frame(id);
        for (std::int32_t turn = 1; turn <= turns; ++turn) {
            CAPTURE(turn);
            REQUIRE_FALSE(field.gone(id));
            next_turn(field, 2);
            field.frame(id);
            REQUIRE_FALSE(field.gone(id));
            end_turn(field);
            field.frame(id);
        }

        CHECK(field.gone(id));
        REQUIRE(field.shots().size() == 1);
        const ObjectId rocket = field.shots().front();
        CHECK(field.projectile(rocket).entity.block.x == px(250));
        CHECK(field.projectile(rocket).entity.block.y < px(0));
        EventListener fires{};
        fires.keys = {.first = 0, .second = static_cast<std::uint8_t>(RegistryKind::FIRES)};
        field.state.objects.add(field.root, fires);
        field.state.settings.max_fires = 4;
        CHECK(field.hit(rocket, field.landscape, HitSide::DOWN));
        field.frame(rocket);
        CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
        // One flame, which spreads.
        const auto flames = all<Fire>(field);
        REQUIRE(flames.size() == 1);
        CHECK(flames.front()->block.launch.generations == ROCKET_FLAMES / 2);
    }
}

TEST_CASE("nothing harms a W1 Rocket that waits", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = pointed_at(field, Weapon::W1_ROCKET, 250, 150);
    REQUIRE(id != NO_OBJECT);
    field.frame(id);
    push(field, id, 100);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    CHECK(field.flight(id) == Flight::ROCKET_WAITING);
}

// ---- the Luzi ----

TEST_CASE("a Luzi's bolt flies straight and bounces off the land as light off a mirror", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    LaunchParams slant = aimed(100, 100, 0, 0);
    // Half a right angle down, a pixel long.
    slant.speed_x = Fixed::from_raw(46341);
    slant.speed_y = Fixed::from_raw(46341);
    const ObjectId id = bolt_of(field, slant);
    REQUIRE(id != NO_OBJECT);
    field.frame(id);
    const EntityBlock& bolt = field.projectile(id).entity.block;
    CHECK(bolt.x.whole() == 100 + 14);
    CHECK(bolt.y.whole() == 100 + 14);
    CHECK(bolt.speed_y == Fixed{});
    CHECK(sparks(field) == 0);
    frames(field, id, 7);
    CHECK(sparks(field) == 1);
    CHECK(field.block(id).surfaced == 1);
    // It bounced on the land's top, 100 across from where it came, and rises.
    CHECK(field.block(id).dig_y.whole() == GROUND - 1);
    CHECK(field.block(id).dig_x.whole() == 199);
    CHECK(field.block(id).dig_speed_x == px(100));
    CHECK(bolt.y.whole() < GROUND - 1);
    CHECK(bolt.x.whole() > 199);
    CHECK(field.land(199, GROUND));
    CHECK(blasts_of(field).empty());

    // Into the sky it is gone.
    Field open = in_play();
    const ObjectId up = bolt_of(open, aimed(100, 100, 0, -1));
    frames(open, up, 60);
    CHECK(open.gone(up));
    CHECK(sparks(open) == 0);
}

TEST_CASE("a Luzi's bolt goes through worms, hurts each once and moves none", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    field.solid(400, 0, 410, GROUND);
    field.place_worm(2, 1, 200, 100);
    const ObjectId id = bolt_of(field, aimed(30, 100, 1, 0));
    // It starts at its own worm's side, which it leaves alone.
    field.place_worm(1, 1, 32, 100);
    frames(field, id, 15);
    CHECK_FALSE(field.gone(id));
    CHECK(field.health(2) == 95);
    CHECK(field.health(1) == 100);
    CHECK(field.worm(2, 1).entity.block.speed_x == Fixed{});
    // It comes back off the wall: only the worm that let it go is new to it.
    frames(field, id, 30);
    CHECK(field.block(id).surfaced == 1);
    CHECK(field.health(2) == 95);
    CHECK(field.health(1) == 95);

    // That one is spared while it still fires: harm would break off its burst.
    Field firing = in_play();
    firing.solid(400, 0, 410, GROUND);
    const ObjectId early = bolt_of(firing, aimed(30, 100, 1, 0));
    firing.place_worm(1, 1, 32, 100);
    firing.worm(1, 1).block.burst_length = 10;
    firing.worm(1, 1).block.burst_shots = 4;
    frames(firing, early, 45);
    CHECK(firing.block(early).surfaced == 1);
    CHECK(firing.health(1) == 100);
}

TEST_CASE("a Luzi's bolt goes through a vehicle too, and dents it once", "[wmd weapons][bt weapons][vehicles]") {
    for (const std::int32_t aside : {0, 60}) {
        CAPTURE(aside);
        Field field = in_play();
        field.state.setup.bt.vehicles.vehicles = 1;
        const ObjectId vehicle = field.state.objects.add(field.launcher, Vehicle{});
        EntityBlock& entity = field.state.objects.get<Vehicle>(vehicle).entity.block;
        entity.layer = Layer::VEHICLES;
        entity.x = px(150);
        entity.y = px(100 - aside);
        entity.mass = Fixed::from_raw(Fixed::ONE_RAW);
        field.state.objects.get<Vehicle>(vehicle).block.health = 100;
        field.state.world.entities.append(vehicle);
        const ObjectId id = bolt_of(field, aimed(30, 100, 1, 0));
        frames(field, id, 25);
        CHECK(field.state.objects.get<Vehicle>(vehicle).block.health == (aside == 0 ? 95 : 100));
    }
}

TEST_CASE("a Luzi's bolt bounces ten times at most", "[wmd weapons][bt weapons]") {
    // Between two walls.
    Field field = in_play();
    field.solid(100, 50, 110, 150);
    field.solid(150, 50, 160, 150);
    const ObjectId id = bolt_of(field, aimed(130, 100, 1, 0));
    frames(field, id, 200);
    CHECK(field.gone(id));
    CHECK(sparks(field) == static_cast<std::size_t>(LUZI_BOUNCES) + 1);
}

TEST_CASE("an Uzi with the bouncing option fires the Luzi's bolts", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    field.worm(1, 1).block.facing = 1;
    GunSettings gun = luzi();
    gun.layers &= ~BULLETS_BOUNCE;
    const auto fire = [&] {
        WeaponDef weapon{};
        set_weapon_settings(weapon, gun);
        field.call(field.worm_id(1, 1),
                   [&](auto&, MatchDelivery& delivery) { fire_gun(delivery, weapon, aimed(100, 100, 1, 1)); });
    };
    fire();
    CHECK(field.shots().empty());
    gun.layers |= BULLETS_BOUNCE;
    fire();
    REQUIRE(field.shots().size() == 1);
    CHECK(field.flight(field.shots().front()) == Flight::LUZI);
    CHECK(field.block(field.shots().front()).fragments[luzi_fragment::DAMAGE] == 5);
}

// ---- the Electric Sheep and the Holy Mine Grenade ----

TEST_CASE("an Electric Sheep's blast shocks the three worms nearest it, each less than the last",
          "[wmd weapons][bt weapons]") {
    Field field({2, 2, 1});
    next_turn(field, 1);
    field.place_worm(1, 1, 260, GROUND - 1);
    field.place_worm(1, 2, 220, GROUND - 1);
    field.place_worm(2, 1, 230, GROUND - 1);
    field.place_worm(2, 2, 200, GROUND - 1);
    field.place_worm(3, 1, 250 + SHEEP_SHOCK_REACH + 1, GROUND - 1);
    field.with_delivery([](MatchDelivery& delivery) { shock_near(delivery, px(250), px(GROUND - 1), 1); });
    CHECK(field.record(1, 1).health == 100 - SHEEP_SHOCKS[0]);
    CHECK(field.record(2, 1).health == 100 - SHEEP_SHOCKS[1]);
    CHECK(field.record(1, 2).health == 100 - SHEEP_SHOCKS[2]);
    CHECK(field.record(2, 2).health == 100);
    CHECK(field.record(3, 1).health == 100);
    CHECK(queued(field, BtSound::BATTERY_ZAP) == 3);
    CHECK(field.shots().size() == 3);
}

TEST_CASE("the blasts of W.M.D's versions throw out mines and give off shocks", "[wmd weapons][bt weapons]") {
    const auto blast = [](Field& field, Fragments kind, std::int32_t count) {
        ShotSet shots = weapon_settings<LaunchSettings>(weapon_of(Weapon::GAS_GRENADE)).shots;
        shots.fragments = {};
        shots.fragments[fragment::KIND] = std::to_underlying(kind);
        shots.fragments[fragment::COUNT] = count;
        const ObjectId id = field.drop(shots, Field::launch_at(250, 150));
        REQUIRE(id != NO_OBJECT);
        set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
        field.frame(id);
        CHECK(field.gone(id));
    };
    Field mines = in_play();
    blast(mines, Fragments::MINES, 3);
    const auto laid = all<Mine>(mines);
    REQUIRE(laid.size() == 3);
    for (const Mine* mine : laid) {
        CHECK(mine->entity.block.speed_y <= Fixed{});
        CHECK(mine->block.dud == 0);
    }

    Field shocks = in_play();
    shocks.place_worm(2, 1, 310, 150);
    blast(shocks, Fragments::SHOCKS, 0);
    CHECK(queued(shocks, BtSound::BATTERY_ZAP) == 1);
}

TEST_CASE("a shot tells every worm of the largest match apart", "[wmd weapons][bt weapons]") {
    Projectile shot{};
    const Struck once = struck_once(shot.block);
    WormBlock worm{};
    for (worm.team = 1; worm.team <= wh::ids::MOST_TEAMS; ++worm.team) {
        for (worm.slot = 1; worm.slot <= wh::ids::TEAM_WORMS; ++worm.slot) {
            CAPTURE(worm.team, worm.slot);
            CHECK_FALSE(has_struck(once, worm));
            note_struck(once, worm);
            CHECK(has_struck(once, worm));
        }
    }

    forget_struck(once);
    worm.team = wh::ids::MOST_TEAMS;
    worm.slot = wh::ids::TEAM_WORMS;
    CHECK_FALSE(has_struck(once, worm));
}
