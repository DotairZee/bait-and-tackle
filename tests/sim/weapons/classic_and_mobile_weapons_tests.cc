// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons from the other games as its matches build them: the
// Sheep on a Rope and the Mole Grenade, Nora's Virus and the Canned Heat, the
// Cracker Jack, Hailey's Comet, the Dice Bomb, the Voodoo Doll, the Flare and
// the E.M.P. Grenade.
#include <manager/crate_drop.hh>
#include <objects/crate.hh>
#include <objects/mine.hh>
#include <weapons/close_quarters.hh>
#include <weapons/comet.hh>
#include <weapons/dice_bomb.hh>
#include <weapons/electromagnet.hh>
#include <weapons/emp.hh>
#include <weapons/flare.hh>
#include <weapons/launch.hh>
#include <weapons/projectile.hh>
#include <weapons/rope_sheep.hh>
#include <weapons/voodoo_doll.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <worms/worm.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/mine.hh>
#include <wh/sim/state/projectile.hh>

#include <support/bt_field.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <utility>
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
using wh::ids::BtSprite;
using wh::math::Fixed;
using wh::sim::testing::px;

namespace {

ObjectId let_go(Field& field, Weapon kind, const LaunchParams& launch) {
    const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(kind)).shots, launch);
    REQUIRE(id != NO_OBJECT);
    return id;
}

// The same, which must be left standing.
ObjectId left(Field& field, Weapon kind, std::int32_t x, std::int32_t fuse_ms = 3000, std::int32_t bounce = 30,
              std::int32_t team = 1) {
    const ObjectId id = left_at(field, kind, x, fuse_ms, bounce, team);
    REQUIRE(id != NO_OBJECT);
    REQUIRE_FALSE(field.gone(id));
    return id;
}

void key(Field& field, ObjectId id, MessageId which) {
    field.deliver(id, Message{.id = which, .payload = payload_of({1}), .size = PAYLOAD_SIZE});
}

void use(Field& field, Weapon kind) {
    field.call(field.worm_id(1, 1), [&](auto&, MatchDelivery& delivery) {
        launch_shot(delivery, weapon_of(kind), Field::launch_at(30, GROUND - 1));
    });
}

// A Sheep on a Rope walking at (250, GROUND - 1) under a ceiling 20 pixels
// thick.
ObjectId sheep_under_ceiling(Field& field) {
    field.solid(0, 0, SIDE, 20);
    const ObjectId id = let_go(field, Weapon::SHEEP_ON_A_ROPE, Field::launch_at(250, GROUND - 1));
    REQUIRE(field.flight(id) == Flight::WALKING);
    REQUIRE(field.block(id).dig_frames == ROPE_SHEEP_THROWS);
    return id;
}

void sink(Field& field, ObjectId id) {
    field.projectile(id).entity.block.drowned = 1;
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field).empty());
}

}  // namespace

// ---- the Sheep on a Rope and the Mole Grenade ----

TEST_CASE("the fire key throws a Sheep on a Rope's rope, lets go, and with no throw left blows it up",
          "[classic weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = sheep_under_ceiling(field);
    CHECK(field.block(id).shot.sprite == std::to_underlying(wh::ids::Sprite::SHEEPWLK));
    for (std::int32_t left = ROPE_SHEEP_THROWS - 1; left >= 0; --left) {
        field.fire_key(id);
        CHECK(field.flight(id) == Flight::ROPE_SHEEP);
        CHECK(field.block(id).shot.sprite == std::to_underlying(BtSprite::ROPE_SHEEP));
        CHECK(hangs(field.projectile(id)));
        CHECK(field.block(id).dig_frames == left);
        field.fire_key(id);
        CHECK_FALSE(hangs(field.projectile(id)));
    }

    field.fire_key(id);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field).size() == 1);
}

TEST_CASE("a rope that catches nothing is thrown all the same", "[classic weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = let_go(field, Weapon::SHEEP_ON_A_ROPE, Field::launch_at(250, GROUND - 1));
    field.fire_key(id);
    CHECK_FALSE(hangs(field.projectile(id)));
    CHECK(field.block(id).dig_frames == ROPE_SHEEP_THROWS - 1);

    // On the land, it walks on.
    field.frame(id);
    CHECK(field.flight(id) == Flight::WALKING);
    CHECK(field.block(id).phase == WalkPhase::WALKING);
    CHECK(field.block(id).shot.sprite == std::to_underlying(wh::ids::Sprite::SHEEPWLK));

    // One of no team too, without telling one.
    LaunchParams nobody = Field::launch_at(200, GROUND - 1);
    nobody.team = 0;
    const ObjectId stray = let_go(field, Weapon::SHEEP_ON_A_ROPE, nobody);
    field.fire_key(stray, 0);
    field.block(stray).shot.flight = Flight::ROPE_SHEEP;
    field.frame(stray);
    CHECK(field.flight(stray) == Flight::WALKING);
}

TEST_CASE("the turn keys swing a Sheep on a Rope", "[classic weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = sheep_under_ceiling(field);
    field.fire_key(id);
    REQUIRE(hangs(field.projectile(id)));
    key(field, id, MessageId::STEER_LEFT);
    CHECK(field.block(id).direction == -1);
    key(field, id, MessageId::STEER_RIGHT);
    CHECK(field.block(id).direction == 1);
    field.fire_key(id);
    REQUIRE_FALSE(hangs(field.projectile(id)));
    const Fixed before = field.projectile(id).entity.block.speed_x;
    key(field, id, MessageId::STEER_RIGHT);
    CHECK(field.projectile(id).entity.block.speed_x > before);
}

TEST_CASE("a Sheep on a Rope lands on its feet, and bounces off a wall", "[classic weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = sheep_under_ceiling(field);
    field.fire_key(id);
    field.fire_key(id);
    REQUIRE(field.flight(id) == Flight::ROPE_SHEEP);
    EntityBlock& entity = field.projectile(id).entity.block;
    entity.speed_x = px(2);
    entity.speed_y = px(2);
    CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    CHECK(entity.speed_x == Fixed{});
    CHECK(entity.speed_y == Fixed{});
    entity.y = px(100);
    entity.speed_x = px(2);
    static_cast<void>(field.hit(id, field.landscape, HitSide::RIGHT));
    CHECK(entity.speed_x != Fixed{});
    CHECK_FALSE(field.gone(id));
}

TEST_CASE("a Mole Grenade bursts into five that dig in and blow up underground", "[classic weapons][bt weapons]") {
    Field field = in_play();
    LaunchParams launch = Field::launch_at(250, GROUND - 5);
    launch.fuse_ms = 1000;
    const ObjectId id = let_go(field, Weapon::MOLE_GRENADE, launch);
    set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
    field.frame(id);
    CHECK(field.gone(id));
    const std::vector<ObjectId> bits = field.shots();
    REQUIRE(bits.size() == 5);
    const ObjectId bit = bits.front();
    CHECK(field.flight(bit) == Flight::MOLE_BIT);
    // Off a worm it bounces, or not, and flies on.
    static_cast<void>(field.hit(bits.back(), field.worm_id(2, 1), HitSide::RIGHT));
    CHECK(field.flight(bits.back()) == Flight::MOLE_BIT);
    static_cast<void>(field.hit(bit, field.landscape, HitSide::DOWN));
    CHECK(field.flight(bit) == Flight::BURROWING);
    std::int32_t frames = 0;
    while (!field.gone(bit) && frames < 1000) {
        field.frame(bit);
        ++frames;
    }

    CHECK(field.gone(bit));
}

// ---- Worms 3's and Worms 4's ----

TEST_CASE("Nora's Virus blows the worms in front away and poisons them", "[mobile weapons][bt weapons]") {
    Field field({2, 2});
    next_turn(field, 1);
    field.place_worm(1, 1, 100, GROUND - 1);
    field.worm(1, 1).block.facing = 1;
    field.place_worm(1, 2, 80, GROUND - 1);                  // behind it
    field.place_worm(2, 1, 100 + SNEEZE_REACH, GROUND - 1);  // as far as it goes
    field.place_worm(2, 2, 120, GROUND - 1 - SNEEZE_UP - 1);  // over it
    use(field, Weapon::NORAS_VIRUS);
    CHECK(field.worm(2, 1).block.poisoned_by != 0);
    CHECK(field.worm(2, 1).entity.block.speed_x > Fixed{});
    CHECK(field.worm(1, 1).block.poisoned_by == 0);
    CHECK(field.worm(1, 2).block.poisoned_by == 0);
    CHECK(field.worm(2, 2).block.poisoned_by == 0);
    CHECK(field.health(2) == 100);
    CHECK(field.clouds().size() == static_cast<std::size_t>(SNEEZE_CLOUDS));
    CHECK(queued(field, BtSound::VIRUS_BUBBLE) == 1);
}

TEST_CASE("the Cracker Jack throws the worm it hits up and away", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    field.worm(1, 1).block.facing = 1;
    field.place_worm(2, 1, 50, GROUND - 1);
    use(field, Weapon::CRACKER_JACK);
    CHECK(field.health(2) == 100 - CRACKER_DAMAGE);
    CHECK(field.health(1) == 100);
    const EntityBlock& thrown = field.worm(2, 1).entity.block;
    CHECK(thrown.speed_x >= Fixed{});
    CHECK(thrown.speed_y <= Fixed{});
    CHECK((thrown.speed_x != Fixed{} || thrown.speed_y != Fixed{}));
    CHECK(queued(field, BtSound::CRACKER_SNAP) == 1);
}

TEST_CASE("the Canned Heat throws five cans, half a second apart", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId first = let_go(field, Weapon::CANNED_HEAT, Field::launch_at(100, 100));
    std::vector<ObjectId> cans = field.shots();
    for (std::int32_t frame = 0; cans.size() < 5 && frame < 200; ++frame) {
        for (const ObjectId id : cans) {
            field.projectile(id).entity.block.settle_hold = 1;
            field.frame(id);
        }

        cans = field.shots();
    }

    CHECK(cans.size() == 5);
    CHECK(cans.front() == first);
    CHECK(blasts_of(field).empty());
}

TEST_CASE("Hailey's Comet comes slantwise through the land to where its marker lies", "[mobile weapons][bt weapons]") {
    for (const std::int32_t way : {-1, 1}) {
        CAPTURE(way);
        Field field = in_play();
        field.solid(0, 40, SIDE, 60);
        LaunchParams launch = Field::launch_at(250, GROUND - 1);
        launch.speed_x = px(way);
        const ObjectId id = let_go(field, Weapon::HAILEYS_COMET, launch);
        CHECK(field.flight(id) == Flight::BEACON);
        field.projectile(id).entity.block.speed_x = {};
        set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
        field.frame(id);
        CHECK(field.flight(id) == Flight::COMET);
        CHECK(queued(field, BtSound::COMET_ROAR) == 1);
        const EntityBlock& entity = field.projectile(id).entity.block;
        CHECK(entity.y == px(-COMET_ABOVE));
        CHECK((entity.x < px(250)) == (way > 0));
        std::int32_t frames = 0;
        while (!field.gone(id) && frames < 1000) {
            field.frame(id);
            ++frames;
        }

        CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
        // Its way through the roof, half as far aside as up.
        CHECK_FALSE(field.land(250 - (way * (GROUND - 1 - 50) / 2), 50));
        CHECK(field.land(250 - (way * ((GROUND - 1 - 50) / 2 + 40)), 50));
        CHECK(field.land(250, 50));
    }
}

TEST_CASE("the Dice Bomb blows up as hard as the face it shows", "[mobile weapons][bt weapons]") {
    std::vector<std::int32_t> faces;
    for (std::uint32_t random = 1; random < 40; ++random) {
        Field field = in_play();
        field.state.data.random.match_random = random * 0x1234567;
        const ObjectId id = left(field, Weapon::DICE_BOMB, 250);
        CHECK(field.flight(id) == Flight::DICE_LYING);
        const std::int32_t face = field.block(id).surfaced;
        CHECK(face >= 1);
        CHECK(face <= DICE_FACES);
        CHECK(field.block(id).shot.explosion_size == face * DICE_BLAST_A_SPOT);
        CHECK(queued(field, BtSound::DICE_ROLL) == 1);
        faces.push_back(face);
        std::int32_t frames = 0;
        while (!field.gone(id) && frames < 1000) {
            field.frame(id);
            ++frames;
        }

        CAPTURE(frames);
        CHECK(std::abs(frames - (DICE_SHOWS_MS / 20)) <= 2);
        CHECK(blasts_of(field).size() == 1);
    }

    std::ranges::sort(faces);
    CHECK(faces.front() == 1);
    CHECK(faces.back() == DICE_FACES);
}

// ---- the Voodoo Doll ----

TEST_CASE("an enemy whose turn it is feels what is done to a Voodoo Doll", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left(field, Weapon::VOODOO_DOLL, 250);
    CHECK(field.flight(id) == Flight::VOODOO_STANDING);
    CHECK(field.block(id).fuse_left_ms == VOODOO_HEALTH);
    field.frame(id);
    field.manager().turn.worm = 1;
    push(field, id, 10);
    CHECK(field.health(1) == 100);
    CHECK(field.block(id).fuse_left_ms == VOODOO_HEALTH - 10);
    end_turn(field);
    push(field, id, 10);
    CHECK(field.health(2) == 100);
    next_turn(field, 2);
    push(field, id, 0);
    CHECK(field.health(2) == 100);
    push(field, id, 30);
    CHECK(field.health(2) == 70);
    CHECK(queued(field, BtSound::VOODOO_PIN) == 1);
    field.manager().turn.worm = 5;
    push(field, id, 10);
    CHECK(field.health(2) == 70);

    // The last of it is all the worm feels, and the doll is done for.
    field.manager().turn.worm = 1;
    field.frame(id);
    push(field, id, 300);
    CHECK(field.health(2) == 30);
    push(field, id, 300);
    CHECK(field.health(2) == 30);
    field.frame(id);
    CHECK(field.gone(id));

    Field sunk = in_play();
    sink(sunk, left(sunk, Weapon::VOODOO_DOLL, 250));

    // One of no team harms nobody.
    Field stray = in_play();
    const ObjectId doll = left(stray, Weapon::VOODOO_DOLL, 250, 3000, 30, 0);
    next_turn(stray, 2);
    stray.manager().turn.worm = 1;
    push(stray, doll, 30);
    CHECK(stray.health(2) == 100);
}

// ---- the Flare ----

TEST_CASE("a Flare burns for four turns", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left(field, Weapon::FLARE, 250);
    CHECK(field.flight(id) == Flight::FLARE_BURNING);
    CHECK(field.block(id).shot.sprite == std::to_underlying(BtSprite::FLARE));
    CHECK(queued(field, BtSound::FLARE_BURN) == 1);
    for (std::int32_t turn = 1; turn <= FLARE_TURNS; ++turn) {
        end_turn(field);
        field.frame(id);
        REQUIRE_FALSE(field.gone(id));
        next_turn(field, 1);
        field.frame(id);
        REQUIRE_FALSE(field.gone(id));
    }

    end_turn(field);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field).empty());

    Field sunk = in_play();
    sink(sunk, left(sunk, Weapon::FLARE, 250));
}

TEST_CASE("the crates come down near a burning Flare", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    const std::uint32_t untouched = field.state.data.random.match_random;
    CHECK_FALSE(drop_by_flare(field.state).has_value());
    CHECK(field.state.data.random.match_random == untouched);
    left(field, Weapon::FLARE, 250);
    std::vector<std::int32_t> across;
    for (std::int32_t drop = 0; drop < 200; ++drop) {
        const ComesIn at = drop_by_flare(field.state).value();
        across.push_back(at.x.whole());
        CHECK(at.y < Fixed{});
    }

    std::ranges::sort(across);
    CHECK(across.front() >= 250 - FLARE_REACH);
    CHECK(across.back() <= 250 + FLARE_REACH);
    CHECK(across.back() - across.front() > FLARE_REACH);
}

TEST_CASE("a Flare's crate comes down on land, not in the water beside it", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    CHECK_FALSE(flare_burns(field.state));
    left(field, Weapon::FLARE, 250);
    CHECK(flare_burns(field.state));
    // Water to the right of the flare's own ledge.
    constexpr std::int32_t SHORE = 260;
    field.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    field.solid(0, GROUND, SHORE, SIDE);
    for (std::int32_t drop = 0; drop < 100; ++drop) {
        CHECK(drop_by_flare(field.state).value().x < px(SHORE));
    }

    // With no land about at all it comes where the flare is.
    field.state.landscape.mask = testing::empty_mask(SIDE, SIDE);
    CHECK(drop_by_flare(field.state).value().x == px(250));
    // A WA match looks for none.
    field.state.setup.bt.on = false;
    CHECK_FALSE(flare_burns(field.state));
}

TEST_CASE("a crate comes in from the sky, or from under a cave's roof", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    CHECK(comes_in_at(field.state, 250, 150).x == px(250));
    CHECK(comes_in_at(field.state, 250, 150).y < Fixed{});
    // Never against the map's sides.
    CHECK(comes_in_at(field.state, 0, 150).x == px(16));
    CHECK(comes_in_at(field.state, SIDE, 150).x == px(SIDE - 16));

    field.state.setup.has_border = true;
    field.solid(0, 0, SIDE, 40);
    CHECK(comes_in_at(field.state, 250, 150).y == px(52));
    // From inside the land it goes up out of it first, and it comes in no lower
    // than asked.
    CHECK(comes_in_at(field.state, 250, GROUND + 10).y == px(52));
    CHECK(comes_in_at(field.state, 250, 45).y == px(45));
    // With land all the way up there is no room anywhere.
    field.solid(0, 0, SIDE, SIDE);
    CHECK(comes_in_at(field.state, 250, 150).y == px(13));
    CHECK(comes_in_at(field.state, 250, -5).y == px(1));
}

// ---- the E.M.P. Grenade ----

TEST_CASE("an E.M.P. Grenade's pulse puts out what is near it, and hurts nobody", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    field.place_worm(2, 1, 255, GROUND - 1);
    const ObjectId magnet = left(field, Weapon::ELECTROMAGNET, 250);
    const ObjectId totem = left(field, Weapon::WORSHIP, 245);
    const ObjectId far = left(field, Weapon::ELECTROMAGNET, 250 + EMP_REACH + 10);
    const ObjectId gun = left(field, Weapon::ELECTROMAGNET, 260);
    field.block(gun).shot.flight = Flight::SENTRY_ARMED;
    Mine mine{};
    mine.entity.block = new_entity_block(field.state, Layer::GRAVESTONES, PIXEL_SHAPE);
    mine.entity.block.x = px(240);
    mine.entity.block.y = px(GROUND - 1);
    mine.block.proximity_on = 1;
    mine.block.trigger_radius = 30;
    const ObjectId laid = field.state.objects.add(field.root, mine);

    const ObjectId grenade = let_go(field, Weapon::EMP_GRENADE, Field::launch_at(250, GROUND - 5));
    set_shot_state(field.projectile(grenade).entity.block, ProjectileState::EXPLODING);
    field.frame(grenade);
    CHECK(field.gone(grenade));
    CHECK(queued(field, BtSound::EMP_PULSE) == 1);
    CHECK(field.health(2) == 100);
    CHECK(field.flight(magnet) == Flight::SWITCHED_OFF);
    CHECK(field.flight(gun) == Flight::SWITCHED_OFF);
    CHECK(field.flight(totem) == Flight::TOTEM_STANDING);
    CHECK(field.flight(far) == Flight::MAGNET_STANDING);
    const MineBlock& dud = field.state.objects.get<Mine>(laid).block;
    CHECK(dud.dud == 1);
    CHECK(dud.trigger_radius == -1);

    // It stands there, and still breaks; lightning wakes it.
    field.frame(magnet);
    CHECK(field.flight(magnet) == Flight::SWITCHED_OFF);
    const ObjectId bolt = pointed_at(field, Weapon::LIGHTNING_STRIKE, 250, GROUND - 1);
    REQUIRE(bolt != NO_OBJECT);
    for (std::int32_t frame = 0; !field.gone(bolt) && frame < 200; ++frame) {
        field.frame(bolt);
    }

    CHECK(field.flight(magnet) == Flight::MAGNET_STANDING);
    push(field, gun, 10);
    field.frame(gun);
    CHECK_FALSE(field.gone(gun));
    push(field, gun, MAGNET_HEALTH);
    field.frame(gun);
    CHECK(field.gone(gun));

    Field sunk = in_play();
    const ObjectId wet = left(sunk, Weapon::ELECTROMAGNET, 250);
    sunk.with_delivery([](MatchDelivery& delivery) { send_pulse(delivery, px(250), px(GROUND), EMP_REACH); });
    REQUIRE(sunk.flight(wet) == Flight::SWITCHED_OFF);
    sink(sunk, wet);
}

TEST_CASE("a Sheep on a Rope in the air, on its rope or under water keeps its way", "[classic weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = sheep_under_ceiling(field);
    field.fire_key(id);
    REQUIRE(hangs(field.projectile(id)));
    field.frame(id);
    CHECK(field.flight(id) == Flight::ROPE_SHEEP);
    field.fire_key(id);
    REQUIRE_FALSE(hangs(field.projectile(id)));
    EntityBlock& entity = field.projectile(id).entity.block;
    entity.y = px(100);
    field.frame(id);
    CHECK(field.flight(id) == Flight::ROPE_SHEEP);
    // Hanging it swings off what it hits.
    field.fire_key(id);
    REQUIRE(hangs(field.projectile(id)));
    static_cast<void>(field.hit(id, field.landscape, HitSide::DOWN));
    CHECK(field.flight(id) == Flight::ROPE_SHEEP);
    field.fire_key(id);
    entity.y = px(GROUND - 1);
    entity.drowned = 1;
    field.frame(id);
    CHECK(field.flight(id) == Flight::ROPE_SHEEP);
}

TEST_CASE("the dice's fuse out while it rolls, it lies where it is", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    LaunchParams launch = Field::launch_at(250, 50);
    launch.speed_x = px(1);
    const ObjectId id = let_go(field, Weapon::DICE_BOMB, launch);
    field.frame(id);
    CHECK(field.flight(id) == Flight::DICE);
    set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    CHECK(field.flight(id) == Flight::DICE_LYING);

    // One that sank goes off without a face.
    const ObjectId wet = let_go(field, Weapon::DICE_BOMB, launch);
    field.projectile(wet).entity.block.drowned = 1;
    set_shot_state(field.projectile(wet).entity.block, ProjectileState::EXPLODING);
    field.frame(wet);
    CHECK(field.gone(wet));
}

TEST_CASE("the virus reaches only so far ahead, and only the worms about as high", "[mobile weapons][bt weapons]") {
    for (const auto& [x, y] : {std::pair{95, GROUND - 1}, std::pair{250, GROUND - 1}, std::pair{120, GROUND - 100},
                               std::pair{120, GROUND + 60}}) {
        CAPTURE(x, y);
        Field field = in_play();
        field.place_worm(1, 1, 100, GROUND - 1);
        field.worm(1, 1).block.facing = 1;
        field.place_worm(2, 1, x, y);
        field.call(field.worm_id(1, 1),
                   [](auto&, MatchDelivery& delivery) { strike_close(delivery, CloseBlow::SNEEZE); });
        CHECK(field.worm(2, 1).block.poisoned_by == 0);
    }
}

TEST_CASE("a pulse passes over what has left the match", "[mobile weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId magnet = left(field, Weapon::ELECTROMAGNET, 250);
    field.state.objects.remove(magnet);
    const ObjectId grenade = let_go(field, Weapon::EMP_GRENADE, Field::launch_at(250, GROUND - 5));
    set_shot_state(field.projectile(grenade).entity.block, ProjectileState::EXPLODING);
    field.frame(grenade);
    CHECK(field.flight(magnet) == Flight::MAGNET_STANDING);
}
