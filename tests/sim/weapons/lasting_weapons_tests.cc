// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons from Worms 2: Armageddon, Worms Reloaded and Worms
// W.M.D that last for turns or act on what the cursor points at: Worship, the
// Electromagnet, the Dodgy Phone Battery, the Unwanted Present, Marked for
// Death, Steal, the Lightning Strike and the Emergency Teleport.
#include <objects/gravestone.hh>
#include <objects/mine.hh>
#include <teams/team_records.hh>
#include <weapons/electromagnet.hh>
#include <weapons/launch.hh>
#include <weapons/phone_battery.hh>
#include <weapons/pointed.hh>
#include <weapons/present.hh>
#include <weapons/projectile.hh>
#include <weapons/set_down.hh>
#include <weapons/totem.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <worms/emergency_teleport.hh>
#include <worms/worm.hh>
#include <worms/worm_revival.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/projectile.hh>

#include <support/bt_field.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace wh::sim;
using testing::blasts_of;
using testing::end_turn;
using testing::Field;
using testing::GROUND;
using testing::in_play;
using testing::left_at;
using testing::next_turn;
using testing::PIXEL_SHAPE;
using testing::pointed_at;
using testing::push;
using testing::queued;
using testing::SIDE;
using testing::weapon_of;
using wh::ids::BtSound;
using wh::math::Fixed;
using wh::sim::testing::px;

namespace {

std::int32_t& mark_of(Field& field, std::size_t team) { return field.state.bt.marks.at(team - 1).at(0); }

std::int32_t marked(Field& field, std::uint32_t team, std::int32_t hit) {
    return marked_hit(field.state, field.worm(team, 1).block, hit);
}

std::int32_t& stock(Field& field, std::size_t alliance, Weapon kind) { return ammo_count(field.state, alliance, kind); }

}  // namespace

// ---- what stays ----

TEST_CASE("a set-down weapon stays where it rests, and its team's shot is over", "[lasting weapons][bt weapons]") {
    for (const auto& [kind, flight] :
         {std::pair{Weapon::WORSHIP, Flight::TOTEM_STANDING}, std::pair{Weapon::ELECTROMAGNET, Flight::MAGNET_STANDING},
          std::pair{Weapon::UNWANTED_PRESENT, Flight::PRESENT_WAITING}}) {
        CAPTURE(kind);
        Field field = in_play();
        const ObjectId id = left_at(field, kind, 250);
        CHECK(field.flight(id) == flight);
        CHECK(field.block(id).launch.team == 0);
        CHECK(field.block(id).dig_time == 1);
        field.frame(id);
        CHECK(field.projectile(id).entity.block.settle_hold == 1);

        // With no land under it it falls.
        field.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
        field.frame(id);
        CHECK(field.projectile(id).entity.block.settle_hold == 0);
        CHECK_FALSE(field.gone(id));

        // Sunk, it is gone without a blast.
        field.projectile(id).entity.block.drowned = 1;
        field.frame(id);
        CHECK(field.gone(id));
        CHECK(blasts_of(field).empty());
    }
}

TEST_CASE("a set-down weapon still in the air falls until it rests", "[lasting weapons][bt weapons]") {
    for (const Weapon kind :
         {Weapon::WORSHIP, Weapon::ELECTROMAGNET, Weapon::PHONE_BATTERY, Weapon::UNWANTED_PRESENT}) {
        CAPTURE(kind);
        Field field = in_play();
        const ObjectId id =
            field.drop(weapon_settings<LaunchSettings>(weapon_of(kind)).shots, Field::launch_at(250, 100));
        REQUIRE(id != NO_OBJECT);
        const Flight falling = field.flight(id);
        field.projectile(id).entity.block.speed_y = px(1);
        field.frame(id);
        CHECK(field.flight(id) == falling);
        // At rest, it is set up at its next frame.
        field.projectile(id).entity.block.speed_x = {};
        field.projectile(id).entity.block.speed_y = {};
        field.projectile(id).entity.block.resting = 1;
        for (std::int32_t frame = 0; field.flight(id) == falling && frame < 2; ++frame) {
            field.projectile(id).entity.block.settle_hold = 1;
            field.frame(id);
        }

        CHECK(field.flight(id) != falling);
    }
}

TEST_CASE("one that no team let go stays with none", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::ELECTROMAGNET, 250, 3000, 30, 0);
    CHECK(field.block(id).dig_time == 0);
}

// ---- Worship ----

TEST_CASE("between turns a side with more totems gains health and the others lose it",
          "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::WORSHIP, 250);
    CHECK(queued(field, BtSound::TOTEM_CHANT) == 1);
    field.frame(id);
    CHECK(field.health(1) == 100);
    end_turn(field);
    field.frame(id);
    field.frame(id);
    CHECK(field.health(1) == 102);
    CHECK(field.health(2) == 98);
    CHECK(queued(field, BtSound::TOTEM_CHANT) == 2);

    // Not again until the turn after.
    next_turn(field, 2);
    field.frame(id);
    CHECK(field.health(1) == 102);

    // As many on each side do nothing, and one of the two does the work.
    const ObjectId other = left_at(field, Weapon::WORSHIP, 300, 3000, 30, 2);
    end_turn(field);
    field.frame(id);
    field.frame(other);
    CHECK(field.health(1) == 102);
    CHECK(field.health(2) == 98);
    CHECK(queued(field, BtSound::TOTEM_CHANT) == 4);
}

TEST_CASE("a totem gives no worm more than 250 health and leaves one with 1", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::WORSHIP, 250);
    field.record(1, 1).health = 249;
    field.record(2, 1).health = 2;
    end_turn(field);
    field.frame(id);
    CHECK(field.health(1) == 250);
    CHECK(field.health(2) == 1);
    next_turn(field, 2);
    end_turn(field);
    field.record(1, 1).health = 300;
    field.frame(id);
    CHECK(field.health(1) == 300);
    CHECK(field.health(2) == 1);

    // A dead worm stays dead.
    next_turn(field, 1);
    end_turn(field);
    field.record(1, 1).health = 0;
    field.frame(id);
    CHECK(field.health(1) == 0);
}

TEST_CASE("any harm breaks a totem", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::WORSHIP, 250);
    push(field, id, 0);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    push(field, id, 1);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});

    Field blown = in_play();
    const ObjectId near = left_at(blown, Weapon::WORSHIP, 250);
    blown.deliver(near, Message{.id = MessageId::EXPLOSION,
                                .payload = payload_of({1, px(250).raw(), px(GROUND + 8).raw(), 100, 50, 0, 2}),
                                .size = PAYLOAD_SIZE});
    blown.frame(near);
    CHECK(blown.gone(near));
}

// ---- the Electromagnet ----

TEST_CASE("an Electromagnet draws the metal that flies near it, or pushes it away", "[lasting weapons][bt weapons]") {
    for (const auto& [bounce, way] : {std::pair{30, 1}, std::pair{60, -1}}) {
        CAPTURE(bounce);
        Field field = in_play();
        const ObjectId id = left_at(field, Weapon::ELECTROMAGNET, 250, 3000, bounce);
        CHECK(field.block(id).direction == way);
        CHECK(field.block(id).fuse_left_ms == MAGNET_HEALTH);
        CHECK(queued(field, BtSound::MAGNET_ON) == 1);

        // A Grenade 100 pixels to its right, one too far, one at rest, and a
        // sheep.
        const auto shot = [&](std::int32_t x, std::int32_t sprite) {
            ShotSet shots = weapon_settings<LaunchSettings>(weapon_of(Weapon::GAS_GRENADE)).shots;
            shots.first_shot.sprite = sprite;
            LaunchParams launch = Field::launch_at(x, GROUND - 1);
            launch.speed_y = px(-1);
            return field.drop(shots, launch);
        };
        const ObjectId near = shot(350, std::to_underlying(wh::ids::Sprite::GRENADE));
        const ObjectId buster = shot(150, std::to_underlying(wh::ids::BtSprite::BUNKER_BUSTER));
        const ObjectId far = shot(505, std::to_underlying(wh::ids::Sprite::GRENADE));
        const ObjectId held = shot(340, std::to_underlying(wh::ids::Sprite::GRENADE));
        field.projectile(held).entity.block.settle_hold = 1;
        const ObjectId wood = shot(330, std::to_underlying(wh::ids::Sprite::SHEEPWLK));
        const ObjectId same = shot(250, std::to_underlying(wh::ids::Sprite::GRENADE));
        const auto before = [&](ObjectId at) { return field.projectile(at).entity.block.speed_x; };
        const std::array others{before(far), before(held), before(wood), before(same)};
        const Fixed near_before = before(near);
        const Fixed buster_before = before(buster);
        field.frame(id);
        CHECK((before(near) - near_before).raw() == -way * MAGNET_FORCE / 100);
        CHECK((before(buster) - buster_before).raw() == way * MAGNET_FORCE / 100);
        CHECK(std::array{before(far), before(held), before(wood), before(same)} == others);
    }
}

TEST_CASE("an Electromagnet draws a mine that flies", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::ELECTROMAGNET, 250);
    Mine mine{};
    mine.entity.block = new_entity_block(field.state, Layer::GRAVESTONES, PIXEL_SHAPE);
    mine.entity.block.x = px(300);
    mine.entity.block.y = px(100);
    mine.entity.block.speed_y = px(1);
    const ObjectId flying = field.state.objects.add(field.root, mine);
    field.frame(id);
    CHECK(field.state.objects.get<Mine>(flying).entity.block.speed_x < Fixed());
}

TEST_CASE("an Electromagnet blows up with its health gone", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::ELECTROMAGNET, 250);
    push(field, id, MAGNET_HEALTH - 1);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    CHECK(field.block(id).fuse_left_ms == 1);
    push(field, id, 1);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
}

// ---- the Dodgy Phone Battery ----

TEST_CASE("a phone battery's shock leaps from worm to worm, weaker each time", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    field.place_worm(2, 1, 200, GROUND - 1);
    field.place_worm(1, 1, 400, GROUND - 1);
    const ObjectId id = left_at(field, Weapon::PHONE_BATTERY, 250);
    CHECK(field.flight(id) == Flight::BATTERY_LIVE);
    for (std::int32_t frame = 1; frame < BATTERY_REST_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.health(2) == 100);
    field.frame(id);
    CHECK(field.health(2) == 100 - BATTERY_FIRST_DAMAGE);
    CHECK(field.health(1) == 100);
    CHECK(queued(field, BtSound::BATTERY_ZAP) == 1);
    CHECK(field.block(id).dig_speed_x == px(250));
    CHECK(field.block(id).dig_x == px(200));
    for (std::int32_t frame = 0; frame < BATTERY_SHOCK_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.health(1) == 100 - BATTERY_FIRST_DAMAGE + BATTERY_DAMAGE_STEP);
    CHECK(field.health(2) == 100 - BATTERY_FIRST_DAMAGE);

    // Every worm shocked, it is over, without a blast.
    for (std::int32_t frame = 0; frame < BATTERY_SHOCK_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.gone(id));
    CHECK(blasts_of(field).empty());
}

TEST_CASE("a phone battery leaves alone the worms too far off or on their way out", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    field.place_worm(1, 1, 50, GROUND - 1);
    field.worm(1, 1).entity.block.state = std::to_underlying(WormState::DEAD);
    field.place_worm(2, 1, 501, GROUND - 1);
    const ObjectId id = left_at(field, Weapon::PHONE_BATTERY, 50);
    for (std::int32_t frame = 0; frame < BATTERY_REST_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.gone(id));
    CHECK(field.health(1) == 100);
    CHECK(field.health(2) == 100);

    // Sunk, it shocks nobody.
    Field sunk = in_play();
    const ObjectId wet = left_at(sunk, Weapon::PHONE_BATTERY, 50);
    sunk.projectile(wet).entity.block.drowned = 1;
    sunk.frame(wet);
    CHECK(sunk.gone(wet));
}

// ---- the Unwanted Present ----

TEST_CASE("a present goes off after the turns its fuse setting gave it, the harder the longer",
          "[lasting weapons][bt weapons]") {
    for (const std::int32_t turns : {1, 3, 5}) {
        CAPTURE(turns);
        Field field = in_play();
        const ObjectId id = left_at(field, Weapon::UNWANTED_PRESENT, 250, turns * 1000);
        CHECK(queued(field, BtSound::PRESENT_TICK) == 1);
        CHECK(present_turns_left(field.state, field.block(id)) == turns);
        end_turn(field);
        field.frame(id);
        CHECK_FALSE(field.gone(id));
        for (std::int32_t turn = 1; turn <= turns; ++turn) {
            next_turn(field, 2);
            field.frame(id);
            REQUIRE_FALSE(field.gone(id));
            CHECK(present_turns_left(field.state, field.block(id)) == turns - turn + 1);
            CHECK(field.block(id).fuse_left_ms == (turns - turn + 1) * 1000);
            end_turn(field);
            field.frame(id);
        }

        CHECK(field.block(id).shot.explosion_size == PRESENT_DAMAGE + (turns * PRESENT_DAMAGE_A_TURN));
        field.frame(id);
        CHECK(field.gone(id));
        CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
    }
}

TEST_CASE("harm leaves a present alone", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::UNWANTED_PRESENT, 250);
    push(field, id, 100);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
}

// ---- Marked for Death ----

TEST_CASE("a mark doubles the hits of the first turn after it that has one", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = pointed_at(field, Weapon::MARKED_FOR_DEATH, 470, GROUND - 5);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(queued(field, BtSound::MARK_SET) == 1);
    CHECK(mark_of(field, 2) == 2);

    // Not yet in the turn it was set in, nor for another worm.
    CHECK(marked(field, 2, 30) == 30);
    next_turn(field, 2);
    CHECK(marked(field, 1, 30) == 30);
    next_turn(field, 1);
    CHECK(marked(field, 2, 30) == 60);
    CHECK(marked(field, 2, 10) == 20);
    next_turn(field, 2);
    CHECK(marked(field, 2, 30) == 30);
    CHECK(mark_of(field, 2) == 0);

    // Never in a WA match.
    field.state.setup.bt.on = false;
    mark_of(field, 2) = 1;
    CHECK(marked(field, 2, 30) == 30);
}

TEST_CASE("a mark needs an enemy worm at the cursor", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    const auto fits = [&](std::int32_t x, std::int32_t y) {
        return pointed_target_fits(field.state, Flight::MARK, 1, px(x), px(y));
    };
    CHECK(fits(480, GROUND - 1));
    CHECK(fits(480 - POINTED_REACH, GROUND - 1));
    CHECK_FALSE(fits(480 - POINTED_REACH - 1, GROUND - 1));
    CHECK_FALSE(fits(30, GROUND - 1));
    field.worm(2, 1).entity.block.state = std::to_underlying(WormState::DROWNING);
    CHECK_FALSE(fits(480, GROUND - 1));
    CHECK(pointed_target_fits(field.state, Flight::LIGHTNING, 1, px(480), px(10)));

    // The worm itself has moved on by the time it comes.
    const ObjectId id = pointed_at(field, Weapon::MARKED_FOR_DEATH, 200, 20);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(mark_of(field, 2) == 0);

    // The fire key asks about the worm's own weapon.
    WormBlock& worm = field.worm(1, 1).block;
    worm.target_x = px(200).raw();
    worm.target_y = px(20).raw();
    CHECK(points_at_nothing(field.state, weapon_of(Weapon::MARKED_FOR_DEATH), worm));
    CHECK_FALSE(points_at_nothing(field.state, weapon_of(Weapon::LIGHTNING_STRIKE), worm));
    CHECK_FALSE(points_at_nothing(field.state, weapon_of(Weapon::WORSHIP), worm));
    field.state.setup.bt.on = false;
    CHECK_FALSE(points_at_nothing(field.state, weapon_of(Weapon::MARKED_FOR_DEATH), worm));
}

// ---- Steal ----

TEST_CASE("Steal takes one of a weapon the enemy has a few of", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    CHECK_FALSE(pointed_target_fits(field.state, Flight::STEAL, 1, px(480), px(GROUND)));
    const ObjectId vain = pointed_at(field, Weapon::STEAL, 480, GROUND - 1);
    field.frame(vain);
    CHECK(field.gone(vain));
    CHECK(queued(field, BtSound::STEAL) == 0);

    // An endless supply is left alone.
    stock(field, 1, Weapon::BAZOOKA) = -1;
    stock(field, 1, Weapon::BOOMERANG) = 2;
    CHECK(pointed_target_fits(field.state, Flight::STEAL, 1, px(480), px(GROUND)));
    const ObjectId id = pointed_at(field, Weapon::STEAL, 480, GROUND - 1);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(stock(field, 1, Weapon::BOOMERANG) == 1);
    CHECK(stock(field, 0, Weapon::BOOMERANG) == 1);
    CHECK(stock(field, 1, Weapon::BAZOOKA) == -1);
    CHECK(queued(field, BtSound::STEAL) == 1);

    const ObjectId nobody = pointed_at(field, Weapon::STEAL, 200, 20);
    field.frame(nobody);
    CHECK(field.gone(nobody));
    CHECK(stock(field, 1, Weapon::BOOMERANG) == 1);
}

// ---- the Lightning Strike ----

namespace {

// The bolt's whole time.
void strike(Field& field, std::int32_t x, std::int32_t y) {
    const ObjectId id = pointed_at(field, Weapon::LIGHTNING_STRIKE, x, y);
    std::int32_t frames = 0;
    while (!field.gone(id) && frames < 100) {
        field.frame(id);
        ++frames;
    }

    CHECK(frames == LIGHTNING_FRAMES);
    CHECK(queued(field, BtSound::LIGHTNING) == 1);
}

}  // namespace

TEST_CASE("the Lightning Strike heals and cures a worm", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    WormBlock& worm = field.worm(1, 1).block;
    worm.poison = 5;
    worm.poisoned_by = 2;
    strike(field, 35, GROUND - 5);
    CHECK(field.health(1) == 130);
    CHECK(worm.poison == 0);
    CHECK(worm.poisoned_by == 0);

    // One with no health left, on its way out, gets none back.
    Field late = in_play();
    late.record(1, 1).health = 0;
    strike(late, 35, GROUND - 5);
    CHECK(late.health(1) == 0);

    // At nothing it does nothing.
    Field empty = in_play();
    strike(empty, 250, 20);
    CHECK(empty.health(1) == 100);
    CHECK(empty.health(2) == 100);
}

TEST_CASE("the Lightning Strike turns guns, charges magnets and breaks what breaks", "[lasting weapons][bt weapons]") {
    Field magnet = in_play();
    const ObjectId on = left_at(magnet, Weapon::ELECTROMAGNET, 250);
    push(magnet, on, 20);
    strike(magnet, 250, GROUND - 5);
    CHECK(magnet.block(on).fuse_left_ms == MAGNET_HEALTH);

    Field gun = in_play();
    const ObjectId guard = left_at(gun, Weapon::SENTRY_GUN, 250, 3000, 30, 2);
    REQUIRE(gun.flight(guard) == Flight::SENTRY_ARMED);
    CHECK(gun.block(guard).dig_time == 2);
    strike(gun, 250, GROUND - 5);
    CHECK(gun.block(guard).dig_time == 1);

    Field totem = in_play();
    const ObjectId standing = left_at(totem, Weapon::WORSHIP, 250);
    strike(totem, 250, GROUND - 5);
    totem.frame(standing);
    CHECK(totem.gone(standing));

    // A shot in flight is no target.
    Field shot = in_play();
    const ObjectId flying = shot.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::GAS_GRENADE)).shots,
                                      Field::launch_at(250, GROUND - 5));
    strike(shot, 250, GROUND - 5);
    CHECK_FALSE(shot.gone(flying));
}

namespace {

// A field where each team has two worms, and team 1's second lies under its
// gravestone at (200, GROUND - 1).
struct Graveyard : Field {
    Graveyard() : Field({2, 2}) {
        next_turn(*this, 1);
        state.setup.map_height = SIDE;
        place_worm(1, 2, 200, GROUND - 1);
        place_worm(2, 2, 440, GROUND - 1);
        record(1, 2).health = 0;
        call(worm_id(1, 2), [&](auto&, MatchDelivery& delivery) {
            stone = spawn_gravestone(delivery, 1, px(200), px(GROUND - 1), 1);
        });
        remember_grave(state, worm(1, 2), stone);
        state.objects.remove(worm_id(1, 2));
    }

    ObjectId stone = NO_OBJECT;

    // Team `team`'s worm in `slot`, gone ones left out.
    const Worm* find_worm(std::uint32_t team, std::uint32_t slot) {
        for (const auto& node : state.objects) {
            const auto* const found = std::get_if<Worm>(&node.kind);
            if (found != nullptr && !node.removed && found->block.team == team && found->block.slot == slot) {
                return found;
            }
        }

        return nullptr;
    }
};

}  // namespace

TEST_CASE("the Lightning Strike raises a dead worm from its grave", "[lasting weapons][bt weapons]") {
    Graveyard field;
    REQUIRE(field.find_worm(1, 2) == nullptr);
    strike(field, 205, GROUND - 5);
    const Worm* const risen = field.find_worm(1, 2);
    REQUIRE(risen != nullptr);
    CHECK(field.record(1, 2).health == LIGHTNING_HEALTH);
    CHECK(risen->entity.block.x == px(200));
    CHECK(worm_state_of(risen->entity.block) == WormState::IDLE);
    CHECK(field.state.bt.graves.at(0).at(1) == 0);
    CHECK(field.gone(field.stone));
}

TEST_CASE("a grave nobody remembers, and one of a team with no worm left, stay", "[lasting weapons][bt weapons]") {
    Graveyard lost;
    lost.state.bt.graves = {};
    strike(lost, 205, GROUND - 5);
    CHECK(lost.find_worm(1, 2) == nullptr);
    CHECK_FALSE(lost.gone(lost.stone));

    Graveyard last;
    last.record(1, 1).health = 0;
    strike(last, 205, GROUND - 5);
    CHECK(last.find_worm(1, 2) == nullptr);
    CHECK_FALSE(last.gone(last.stone));

    // A WA match keeps no graves.
    Field wa;
    wa.state.setup.bt.on = false;
    remember_grave(wa.state, wa.worm(1, 1), wa.landscape);
    CHECK(wa.state.bt.graves.at(0).at(0) == 0);
}

// ---- the Emergency Teleport ----

TEST_CASE("the Emergency Teleport takes the whole team to places apart", "[lasting weapons][bt weapons]") {
    Field field({3, 1});
    next_turn(field, 1);
    field.state.setup.map_height = SIDE;
    field.state.data.frame.water_level = SIDE - 40;
    field.place_worm(1, 2, 60, GROUND - 1);
    field.place_worm(1, 3, 90, GROUND - 1);
    field.worm(1, 3).entity.block.state = std::to_underlying(WormState::DEAD);
    field.call(field.worm_id(1, 1), [](auto& object, MatchDelivery& delivery) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
            teleport_team(object, delivery);
        }
    });
    CHECK(worm_state_of(field.worm(1, 1).entity.block) == WormState::TELEPORTING);
    CHECK(worm_state_of(field.worm(1, 2).entity.block) == WormState::TELEPORTING);
    CHECK(worm_state_of(field.worm(1, 3).entity.block) == WormState::DEAD);
    CHECK(worm_state_of(field.worm(2, 1).entity.block) != WormState::TELEPORTING);
    const WormBlock& first = field.worm(1, 1).block;
    const WormBlock& second = field.worm(1, 2).block;
    const auto apart = [](std::int32_t one, std::int32_t other) {
        return std::abs(Fixed::from_raw(one).whole() - Fixed::from_raw(other).whole()) >= 32;
    };
    CHECK((apart(first.target_x, second.target_x) || apart(first.target_y, second.target_y)));

    // On a map of no width there is no place for them: they stay.
    Field full;
    full.state.setup.map_width = 0;
    full.call(full.worm_id(1, 1), [](auto& object, MatchDelivery& delivery) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
            teleport_team(object, delivery);
        }
    });
    CHECK(worm_state_of(full.worm(1, 1).entity.block) != WormState::TELEPORTING);
}

TEST_CASE("the Emergency Teleport takes the last place drawn when none is far from the others",
          "[lasting weapons][bt weapons]") {
    // Room for one place only: every worm that arrives is drawn there.
    Field field({3, 1});
    next_turn(field, 1);
    field.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    field.solid(0, 0, SIDE, SIDE);
    for (std::int32_t row = GROUND - 40; row < GROUND; ++row) {
        for (std::int32_t column = 240; column < 262; ++column) {
            const std::size_t at = (static_cast<std::size_t>(row) * field.state.landscape.mask.stride) +
                                   static_cast<std::size_t>(column / 8);
            field.state.landscape.mask.rows[at] =
                static_cast<std::uint8_t>(field.state.landscape.mask.rows[at] & ~(1U << (column % 8)));
        }
    }

    field.state.setup.map_height = SIDE;
    field.place_worm(1, 2, 60, GROUND - 1);
    field.place_worm(1, 3, 90, GROUND - 1);
    field.call(field.worm_id(1, 1), [](auto&, MatchDelivery& delivery) {
        launch_shot(delivery, weapon_of(Weapon::EMERGENCY_TELEPORT), Field::launch_at(30, GROUND - 1));
    });
    CHECK(worm_state_of(field.worm(1, 1).entity.block) == WormState::TELEPORTING);
}

// ---- what is on its way out of the match ----

TEST_CASE("Bait & Tackle's weapons pass over what has left the match this frame", "[lasting weapons][bt weapons]") {
    // The first totem gone, the second does the work.
    Field field = in_play();
    const ObjectId first = left_at(field, Weapon::WORSHIP, 200);
    const ObjectId second = left_at(field, Weapon::WORSHIP, 250);
    field.state.objects.remove(first);
    field.state.objects.remove(field.worm_id(2, 1));
    end_turn(field);
    field.frame(second);
    CHECK(field.health(1) == 100 + TOTEM_HEALTH);
    CHECK(field.health(2) == 100);

    // A magnet pulls nothing that is gone, that sank or that lies still.
    Field pulled = in_play();
    const ObjectId magnet = left_at(pulled, Weapon::ELECTROMAGNET, 250);
    std::vector<ObjectId> metal;
    for (std::int32_t index = 0; index < 5; ++index) {
        metal.push_back(
            pulled.drop(testing::dropped(Weapon::BUNKER_BUSTER), Field::launch_at(260 + index, GROUND - 60)));
        REQUIRE(metal.back() != NO_OBJECT);
        pulled.projectile(metal.back()).entity.block.speed_y = px(-1);
    }

    pulled.state.objects.remove(metal[0]);
    pulled.projectile(metal[1]).entity.block.drowned = 1;
    pulled.projectile(metal[2]).entity.block.settle_hold = 1;
    pulled.projectile(metal[4]).entity.block.speed_x = {};
    pulled.projectile(metal[4]).entity.block.speed_y = {};
    pulled.projectile(metal[4]).entity.block.active_this_tick = 0;
    const auto speed = [&](std::size_t index) { return pulled.projectile(metal[index]).entity.block.speed_x; };
    const std::array before{speed(0), speed(1), speed(2), speed(3), speed(4)};
    pulled.frame(magnet);
    CHECK(speed(0) == before[0]);
    CHECK(speed(1) == before[1]);
    CHECK(speed(2) == before[2]);
    CHECK(speed(3) != before[3]);
    CHECK(speed(4) == before[4]);
}

TEST_CASE("a phone battery shocks the first of two worms as near", "[lasting weapons][bt weapons]") {
    Field field = in_play();
    field.place_worm(1, 1, 280, GROUND - 1);
    field.place_worm(2, 1, 220, GROUND - 1);
    const ObjectId id = left_at(field, Weapon::PHONE_BATTERY, 250);
    for (std::int32_t frame = 0; frame < BATTERY_REST_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.health(1) == 100 - BATTERY_FIRST_DAMAGE);
    CHECK(field.health(2) == 100);
}

TEST_CASE("a phone battery shocks no more worms than it has shocks, those of the last teams too",
          "[lasting weapons][bt weapons]") {
    Field field({2, 2, 2, 3, 3});
    next_turn(field, 1);
    std::int32_t x = 160;
    for (const auto& [team, worms] : {std::pair{1U, 2U}, {2U, 2U}, {3U, 2U}, {4U, 3U}, {5U, 3U}}) {
        for (std::uint32_t slot = 1; slot <= worms; ++slot) {
            field.place_worm(team, slot, x, GROUND - 1);
            x += 15;
        }
    }

    const ObjectId id = left_at(field, Weapon::PHONE_BATTERY, 250);
    std::int32_t frames = 0;
    while (!field.gone(id) && frames < 1000) {
        field.frame(id);
        ++frames;
    }

    CHECK(field.gone(id));
    CHECK(queued(field, BtSound::BATTERY_ZAP) == static_cast<std::size_t>(BATTERY_SHOCKS));
}

TEST_CASE("lightning strikes a mine, a crate and an oil drum too", "[lasting weapons][bt weapons]") {
    const auto struck = [](auto object, Layer layer) {
        Field field = in_play();
        object.entity.block = new_entity_block(field.state, layer, testing::PIXEL_SHAPE);
        object.entity.block.x = px(250);
        object.entity.block.y = px(GROUND - 1);
        field.state.world.entities.append(field.state.objects.add(field.root, object));
        strike(field, 250, GROUND - 5);
        CHECK(field.health(1) == 100);
        CHECK(field.health(2) == 100);
    };
    struck(Mine{}, Layer::MINES);
    struck(Crate{}, Layer::CRATES);
    struck(OilDrum{}, Layer::OIL_DRUMS);
}

TEST_CASE("a grave deep in the land gives its worm up where there is room, and keeps it where there is none",
          "[lasting weapons][bt weapons]") {
    Graveyard deep;
    deep.solid(190, 100, 210, GROUND);
    strike(deep, 216, GROUND - 5);
    const Worm* const risen = deep.find_worm(1, 2);
    REQUIRE(risen != nullptr);
    CHECK(risen->entity.block.x == px(200));
    CHECK(risen->entity.block.y.whole() >= 90);
    CHECK(risen->entity.block.y.whole() < 100);

    Graveyard deepest;
    deepest.solid(190, 0, 210, GROUND);
    strike(deepest, 216, GROUND - 5);
    CHECK(deepest.find_worm(1, 2) == nullptr);
    CHECK_FALSE(deepest.gone(deepest.stone));
}

TEST_CASE("a worm raised before its team had a bag to draw from joins none", "[lasting weapons][bt weapons]") {
    Graveyard old;
    old.state.settings.logic_version = 92;
    strike(old, 205, GROUND - 5);
    REQUIRE(old.find_worm(1, 2) != nullptr);
    CHECK(old.team(1).block.worm_bag_count == 0);
}
