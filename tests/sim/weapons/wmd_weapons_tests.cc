// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons from Worms W.M.D as its matches build them: the
// Drone, the Tasty Worm Lick, the Worm Stinger and the W1 Rocket; and what its
// versions of the Uzi, the Holy Hand Grenade and the Sheep do: the Luzi's
// bullets that bounce, the mines thrown out and the shocks.
#include <manager/crate_drop.hh>
#include <objects/crate.hh>
#include <objects/mine.hh>
#include <weapons/drone.hh>
#include <weapons/gunfire.hh>
#include <weapons/lash.hh>
#include <weapons/projectile.hh>
#include <weapons/ricochet.hh>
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

// The ways of a Luzi's bullet fired from (x, y), each from where to where.
struct Leg {
    std::int32_t from_x;
    std::int32_t from_y;
    std::int32_t to_x;
    std::int32_t to_y;

    bool operator==(const Leg&) const = default;
};

GunSettings luzi(std::int32_t range) {
    GunSettings gun{};
    gun.pellets = 1;
    gun.layers = 0x421C7E | BULLETS_BOUNCE;
    gun.damage = 5;
    gun.range = range;
    return gun;
}

std::vector<Leg> legs_of(Field& field, const LaunchParams& shot, std::int32_t range = 1000) {
    const GunSettings gun = luzi(range);
    field.call(field.worm_id(1, 1), [&](auto&, MatchDelivery& delivery) { fire_ricochet(delivery, gun, shot); });
    std::vector<Leg> legs;
    for (const ObjectId id : field.shots()) {
        const LaunchParams& way = field.block(id).launch;
        CHECK(field.block(id).shot.sprite == std::to_underlying(BtSprite::LUZI_BOLT));
        legs.push_back({way.x.whole(), way.y.whole(), way.target_x.whole(), way.target_y.whole()});
    }

    return legs;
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

// ---- the tongue and the tail ----

TEST_CASE("the tongue leaves six sticky blobs along its way, each going off after the last",
          "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = let_go(field, Weapon::TASTY_WORM_LICK, aimed(100, 100, 5, 0));
    CHECK(field.flight(id) == Flight::LASH);
    field.state.bt.licked.at(1).at(0) = 7;
    field.frame(id);
    CHECK(queued(field, BtSound::TONGUE_LASH) == 1);
    CHECK_FALSE(is_tail(field.block(id)));
    CHECK(field.block(id).heading == LICK_REACH);
    // Each lick takes its own share of a worm.
    CHECK(field.state.bt.licked.at(1).at(0) == 0);
    frames(field, id, 100);
    CHECK(field.gone(id));
    const std::vector<ObjectId> blobs = field.shots();
    REQUIRE(blobs.size() == static_cast<std::size_t>(LICK_BLOBS));
    std::int32_t fuse = LICK_BLOB_FUSE_MS;
    std::int32_t x = 100;
    for (const ObjectId blob : blobs) {
        CHECK(is_lick_blob(field.block(blob).shot));
        CHECK(field.block(blob).shot.fuse_ms == fuse);
        x += LICK_REACH / LICK_BLOBS;
        CHECK(field.block(blob).launch.x == px(x));
        CHECK(field.block(blob).launch.y == px(100));
        fuse += LICK_BLOB_GAP_MS;
    }

    set_shot_state(field.projectile(blobs.front()).entity.block, ProjectileState::EXPLODING);
    field.frame(blobs.front());
    CHECK(field.gone(blobs.front()));
    CHECK(blasts_of(field).size() == 1);
    CHECK_FALSE(field.state.bt.lick_bursts);
}

TEST_CASE("the blobs of one lick take no more than 40 of a worm", "[wmd weapons][bt weapons]") {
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
    const ShotSet lick = weapon_settings<LaunchSettings>(weapon_of(Weapon::TASTY_WORM_LICK)).shots;
    ShotSet blob = lick;
    blob.first_shot = lick.second_shot;
    for (std::int32_t left = LICK_BLOBS; left > 0; --left) {
        const ObjectId id = near.drop(blob, Field::launch_at(250, GROUND - 3));
        REQUIRE(id != NO_OBJECT);
        set_shot_state(near.projectile(id).entity.block, ProjectileState::EXPLODING);
        near.frame(id);
    }

    CHECK(near.health(2) == 100 - LICK_MOST);
}

TEST_CASE("the tongue goes no farther than the land", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    field.solid(140, 50, 150, 150);
    const ObjectId id = let_go(field, Weapon::TASTY_WORM_LICK, aimed(100, 100, 5, 0));
    field.frame(id);
    CHECK(field.block(id).heading == 40);
    frames(field, id, 100);
    const std::vector<ObjectId> blobs = field.shots();
    // The third lies at the land, and none past it.
    REQUIRE(blobs.size() == 3);
    CHECK(field.block(blobs.back()).launch.x == px(135));
}

TEST_CASE("the tail leaves four stingers along its way, and only as many as fit", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = let_go(field, Weapon::WORM_STINGER, aimed(100, 150, 5, 0));
    field.frame(id);
    CHECK(is_tail(field.block(id)));
    CHECK(field.shots().size() == 1);
    frames(field, id, 100);
    CHECK(field.gone(id));
    const std::vector<ObjectId> stingers = field.shots();
    REQUIRE(stingers.size() == static_cast<std::size_t>(STINGERS));
    CHECK(field.flight(stingers.front()) == Flight::STINGER);
    CHECK(field.block(stingers.front()).launch.x == px(100 + (4 * (TAIL_REACH / STINGERS))));

    Field walled = in_play();
    walled.solid(180, 50, 190, 160);
    const ObjectId cut = let_go(walled, Weapon::WORM_STINGER, aimed(100, 150, 5, 0));
    frames(walled, cut, 100);
    CHECK(walled.shots().size() == 2);
}

TEST_CASE("a stinger stings each worm that comes near it once, and any harm destroys it", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId tail = let_go(field, Weapon::WORM_STINGER, aimed(100, GROUND - 2, 5, 0));
    frames(field, tail, 100);
    REQUIRE_FALSE(field.shots().empty());
    const ObjectId id = field.shots().back();
    EntityBlock& entity = field.projectile(id).entity.block;
    entity.y = px(GROUND - 1);
    set_shot_state(entity, ProjectileState::EXPLODING);
    field.frame(id);
    CHECK(field.flight(id) == Flight::STINGER_SET);
    // It stings nobody for a quarter of a second.
    field.place_worm(2, 1, entity.x.whole() + STINGER_REACH, GROUND - 1);
    frames(field, id, STINGER_ARMS_FRAMES);
    CHECK(field.health(2) == 100);
    field.frame(id);
    CHECK(field.block(id).dig_frames == STING_FRAMES);
    field.frame(id);
    CHECK(field.health(2) == 100 - STINGER_DAMAGE);
    CHECK(queued(field, BtSound::STING) == 1);
    push(field, id, 0);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    push(field, id, 1);
    field.frame(id);
    CHECK(field.gone(id));

    // One in the water is gone.
    Field sunk = in_play();
    const ObjectId other = let_go(sunk, Weapon::WORM_STINGER, aimed(100, GROUND - 2, 5, 0));
    frames(sunk, other, 100);
    const ObjectId wet = sunk.shots().back();
    set_shot_state(sunk.projectile(wet).entity.block, ProjectileState::EXPLODING);
    sunk.frame(wet);
    sunk.projectile(wet).entity.block.drowned = 1;
    sunk.frame(wet);
    CHECK(sunk.gone(wet));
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

TEST_CASE("a Luzi's bullet bounces off the land as light off a mirror", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    CHECK(legs_of(field, aimed(100, 100, 1, 1), 150) == std::vector<Leg>{{100, 100, 199, 199}, {199, 199, 249, 149}});

    // Off a wall too, and into a worm, which it hurts and doesn't move.
    Field walled = in_play();
    walled.solid(200, 0, 210, GROUND);
    walled.place_worm(2, 1, 169, 130);
    // Half a right angle down, a pixel long.
    LaunchParams slant = aimed(100, 0, 0, 0);
    slant.speed_x = Fixed::from_raw(46341);
    slant.speed_y = Fixed::from_raw(46341);
    const std::vector<Leg> legs = legs_of(walled, slant);
    REQUIRE(legs.size() == 2);
    CAPTURE(legs[1].from_x, legs[1].from_y, legs[1].to_x, legs[1].to_y);
    CHECK(legs[0] == Leg{100, 0, 199, 99});
    CHECK(legs[1] == Leg{199, 99, 169, 130});
    CHECK(walled.health(2) == 95);
    CHECK(walled.worm(2, 1).entity.block.speed_x == Fixed{});
    CHECK(blasts_of(walled).empty());
    CHECK(walled.land(200, 100));

    // Into the sky it is gone.
    Field open = in_play();
    CHECK(legs_of(open, aimed(100, 100, 0, -1), 50) == std::vector<Leg>{{100, 100, 100, 50}});
}

TEST_CASE("a Luzi's bullet bounces ten times at most", "[wmd weapons][bt weapons]") {
    // From inside the land, which has no side there, it turns straight back.
    Field buried = in_play();
    CHECK(legs_of(buried, aimed(250, 300, 1, 0)).size() == static_cast<std::size_t>(LUZI_BOUNCES) + 1);
}

TEST_CASE("an Uzi with the bouncing option fires the Luzi's bullets", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    field.worm(1, 1).block.facing = 1;
    GunSettings gun = luzi(1000);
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
    CHECK(field.shots().size() >= 2);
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

TEST_CASE("the tongue goes out slower than it comes back, the tail as fast", "[wmd weapons][bt weapons]") {
    ProjectileBlock tongue{};
    tongue.dig_time = LICK_BLOBS * LICK_BLOB_FRAMES / 2;
    CHECK(lash_out(tongue) == LASH_WHOLE / 2);
    tongue.dig_time = LICK_BLOBS * LICK_BLOB_FRAMES;
    CHECK(lash_out(tongue) == LASH_WHOLE);
    tongue.dig_time += 5;
    CHECK(lash_out(tongue) == LASH_WHOLE / 2);
    tongue.dig_time += 100;
    CHECK(lash_out(tongue) == 0);

    ProjectileBlock tail{};
    tail.second_shot.flight = Flight::STINGER;
    tail.dig_time = 10;
    CHECK(lash_out(tail) == LASH_WHOLE / 2);
    tail.dig_time = 20;
    CHECK(lash_out(tail) == LASH_WHOLE);
    tail.dig_time = 30;
    CHECK(lash_out(tail) == LASH_WHOLE / 2);
}

TEST_CASE("a Luzi's bolts wait for those before them and are seen no farther than they need",
          "[wmd weapons][bt weapons]") {
    Field field = in_play();
    REQUIRE(legs_of(field, aimed(100, 100, 1, 1), 150).size() == 2);
    const std::vector<ObjectId> bolts = field.shots();
    CHECK(field.block(bolts[0]).launch.fuse_ms == 0);
    CHECK(field.block(bolts[1]).launch.fuse_ms > 0);
    CHECK(shown_age(field.block(bolts[1])) < 0);

    // One into the sky is over soon, for all its range.
    Field open = in_play();
    const std::vector<Leg> legs = legs_of(open, aimed(100, 100, 0, -1), 30000);
    REQUIRE(legs.size() == 1);
    CHECK(legs.front().to_y == 100 - 1500);
    CHECK(open.block(open.shots().front()).shot.fuse_ms < 100);
}

TEST_CASE("a Luzi's bullet goes no farther than its range, bounce or not", "[wmd weapons][bt weapons]") {
    Field field = in_play();
    LaunchParams straight = aimed(100, 100, 0, 1);
    const std::vector<Leg> legs = legs_of(field, straight, GROUND - 100 + 1);
    REQUIRE_FALSE(legs.empty());
    CHECK(legs.front() == Leg{100, 100, 100, GROUND - 1});
    CHECK(legs.size() <= 2);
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
