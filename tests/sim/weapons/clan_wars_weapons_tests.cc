// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons from Worms Revolution and Worms Clan Wars as its
// matches build them: the Mega Mortar, the Whoopsie Cushion, the Winged Monkey,
// Boggy B, the Bovine Blitz, the Teleport Gun, the Teleswap, the Teleshield, the
// Knock-Out, the Crate Strike, The Equaliser, the Gravedigger and the Worm
// Charm.
#include <objects/gravestone.hh>
#include <teams/team_records.hh>
#include <weapons/close_quarters.hh>
#include <weapons/launch.hh>
#include <weapons/pointed.hh>
#include <weapons/projectile.hh>
#include <weapons/sky_drops.hh>
#include <weapons/teleport_bolt.hh>
#include <weapons/weapon_settings.hh>
#include <weapons/whoopsie.hh>
#include <weapons/worm_charm.hh>
#include <world/entities.hh>
#include <worms/worm.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/oil_drum.hh>
#include <wh/sim/state/projectile.hh>

#include <support/bt_field.hh>
#include <support/match_checks.hh>
#include <support/raw_payload.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <variant>
#include <vector>

using namespace wh::sim;
using testing::blasts_of;
using testing::dropped;
using testing::end_turn;
using testing::Field;
using testing::GROUND;
using testing::in_play;
using testing::left_at;
using testing::next_turn;
using testing::pointed_at;
using testing::push;
using testing::queued;
using testing::SIDE;
using testing::weapon_of;
using wh::ids::BtSound;
using wh::math::Fixed;
using wh::sim::testing::px;

namespace {

// Two worms a team: team 1's at 30 and 200, team 2's at 480 and 440.
Field pairs() {
    Field field({2, 2});
    field.state.setup.map_height = SIDE;
    field.place_worm(1, 2, 200, GROUND - 1);
    field.place_worm(2, 2, 440, GROUND - 1);
    next_turn(field, 1);
    return field;
}

// The things of one kind in the match.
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

// Team 1's first worm fires a weapon where it stands.
void use(Field& field, Weapon kind) {
    field.call(field.worm_id(1, 1), [&](auto&, MatchDelivery& delivery) {
        launch_shot(delivery, weapon_of(kind), Field::launch_at(30, GROUND - 1));
    });
}

ObjectId grave(Field& field, std::int32_t x) {
    ObjectId stone = NO_OBJECT;
    field.with_delivery(
        [&](MatchDelivery& delivery) { stone = spawn_gravestone(delivery, 1, px(x), px(GROUND - 1), 1); });
    return stone;
}

// Whether `kind`'s point is allowed at (x, y) for `team`.
bool may_point(const Field& field, Weapon kind, std::uint32_t team, std::int32_t x, std::int32_t y) {
    return pointed_target_fits(field.state, dropped(kind).first_shot.flight, team, px(x), px(y));
}

std::int32_t charmed(const Field& field, std::int32_t hit) { return charmed_hit(field.state, hit); }

}  // namespace

// ---- the Mega Mortar and the Whoopsie Cushion ----

TEST_CASE("a Mega Mortar's shell bursts into three", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    LaunchParams launch = Field::launch_at(250, GROUND - 5);
    launch.speed_y = px(3);
    const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::MEGA_MORTAR)).shots, launch);
    REQUIRE(id != NO_OBJECT);
    CHECK(field.hit(id, field.landscape, HitSide::DOWN));
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{250});
    CHECK(field.shots().size() == 3);
}

TEST_CASE("a Whoopsie Cushion puffs gas while it moves and blows up where it lies still",
          "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    LaunchParams launch = Field::launch_at(250, 50);
    launch.speed_x = px(1);
    const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::WHOOPSIE_CUSHION)).shots, launch);
    REQUIRE(id != NO_OBJECT);
    for (std::int32_t frame = 1; frame < WHOOPSIE_PUFF_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.clouds().empty());
    field.frame(id);
    REQUIRE(field.clouds().size() == 1);
    CHECK(field.clouds().front().strength == WHOOPSIE_POISON);

    EntityBlock& entity = field.projectile(id).entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.resting = 1;
    entity.settle_hold = 1;
    field.place_worm(2, 1, entity.x.whole() + 40, entity.y.whole());
    field.frame(id);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field).size() == 1);
    CHECK(field.worm(2, 1).block.poisoned_by != 0);

    // In the water it is quiet.
    Field sunk = in_play();
    const ObjectId wet = sunk.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::WHOOPSIE_CUSHION)).shots, launch);
    REQUIRE(wet != NO_OBJECT);
    sunk.projectile(wet).entity.block.drowned = 1;
    for (std::int32_t frame = 0; frame < WHOOPSIE_PUFF_FRAMES; ++frame) {
        sunk.frame(wet);
    }

    CHECK(sunk.clouds().empty());
}

// ---- what comes from the sky ----

TEST_CASE("the Winged Monkey lets an oil drum fall over its target", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    CHECK(may_point(field, Weapon::WINGED_MONKEY, 1, 250, 100));
    CHECK_FALSE(may_point(field, Weapon::WINGED_MONKEY, 1, 250, GROUND - 2));
    const ObjectId id = pointed_at(field, Weapon::WINGED_MONKEY, 250, 100);
    REQUIRE(id != NO_OBJECT);
    for (std::int32_t frame = 1; frame < MONKEY_ARRIVES_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(all<OilDrum>(field).empty());
    field.frame(id);
    const auto drums = all<OilDrum>(field);
    REQUIRE(drums.size() == 1);
    CHECK(drums.front()->entity.block.x == px(250));
    CHECK(drums.front()->entity.block.y == px(100 - MONKEY_DRUM_LIFT));
    CHECK(queued(field, BtSound::MONKEY_SCREECH) == 1);
    for (std::int32_t frame = MONKEY_ARRIVES_FRAMES; frame < MONKEY_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(field.gone(id));
    CHECK(all<OilDrum>(field).size() == 1);
    CHECK(blasts_of(field).empty());

    // Under a roof he lets it go lower.
    Field roofed = in_play();
    roofed.solid(200, 20, 300, 60);
    const ObjectId low = pointed_at(roofed, Weapon::WINGED_MONKEY, 250, 100);
    REQUIRE(low != NO_OBJECT);
    for (std::int32_t frame = 0; frame < MONKEY_ARRIVES_FRAMES; ++frame) {
        roofed.frame(low);
    }

    const auto under = all<OilDrum>(roofed);
    REQUIRE(under.size() == 1);
    CHECK(under.front()->entity.block.y > px(60));
    CHECK(under.front()->entity.block.y <= px(100));
}

TEST_CASE("Boggy B sways, and his grenade lands where he was over when he threw it",
          "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = pointed_at(field, Weapon::BOGGY_B, 250, 150);
    REQUIRE(id != NO_OBJECT);
    // A quarter of a swing, as far to the side as he goes.
    for (std::int32_t frame = 0; frame < BOGGY_SWING_FRAMES / 4; ++frame) {
        field.frame(id);
    }

    CHECK(std::abs(boggy_sway(field.block(id)) - BOGGY_SWAY) <= 1);
    CHECK(queued(field, BtSound::ROTOR) == 1);
    const std::int32_t over = 250 + boggy_sway(field.block(id));
    field.fire_key(id);
    // He has only the one.
    field.frame(id);
    field.fire_key(id);
    CHECK(field.block(id).dig_frames == BOGGY_FALL_FRAMES - 1);
    for (std::int32_t frame = 2; frame < BOGGY_FALL_FRAMES; ++frame) {
        field.frame(id);
    }

    CHECK(blasts_of(field).empty());
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field) == std::vector<std::int32_t>{over});

    // Left alone he throws after five seconds.
    Field alone = in_play();
    const ObjectId left = pointed_at(alone, Weapon::BOGGY_B, 250, 150);
    REQUIRE(left != NO_OBJECT);
    std::int32_t frames = 0;
    while (!alone.gone(left) && frames < 1000) {
        alone.frame(left);
        ++frames;
    }

    CHECK(frames == BOGGY_WAITS_FRAMES + BOGGY_FALL_FRAMES);
}

TEST_CASE("the Bovine Blitz's plane crosses its target the way its worm faces, a cow a press",
          "[clan wars weapons][bt weapons]") {
    for (const std::int32_t way : {-1, 1}) {
        CAPTURE(way);
        Field field = in_play();
        field.worm(1, 1).block.facing = way;
        const ObjectId id = pointed_at(field, Weapon::BOVINE_BLITZ, 250, 150);
        REQUIRE(id != NO_OBJECT);
        // Not before it is on its way.
        field.fire_key(id);
        CHECK(field.shots().size() == 1);
        field.frame(id);
        CHECK(field.projectile(id).entity.block.x == px(250 - (way * BLITZ_RUN_UP)));
        field.frame(id);
        CHECK(field.projectile(id).entity.block.x == px(250 - (way * (BLITZ_RUN_UP - BLITZ_SPEED))));
        // Where the player can see it.
        CHECK(field.projectile(id).entity.block.y >= px(150 - BLITZ_LIFT));

        // Five cows, never two at once, and then it is gone.
        std::size_t cows = 0;
        std::int32_t frames = 0;
        while (!field.gone(id) && frames < 1000) {
            field.fire_key(id);
            const std::size_t now = field.shots().size() - 1;
            if (now != cows) {
                cows = now;
                field.fire_key(id);
                CHECK(field.shots().size() - 1 == cows);
            }

            field.frame(id);
            ++frames;
        }

        CHECK(field.shots().size() == static_cast<std::size_t>(BLITZ_COWS));
        CHECK(frames == ((BLITZ_COWS - 1) * BLITZ_GAP_FRAMES) + 1);
        CHECK(field.flight(field.shots().front()) == Flight::COW);
        CHECK(std::ranges::count(field.events.told<SoundQueued>(), wh::ids::Sound{wh::ids::EffectSample::COW_MOO},
                                 &SoundQueued::sound) == BLITZ_COWS);
    }

    // With none dropped it flies out the other side; and with its worm gone it
    // comes from the left.
    Field field = in_play();
    LaunchParams launch = Field::launch_at(250, 150);
    launch.worm = 0;
    const ObjectId id = field.drop(dropped(Weapon::BOVINE_BLITZ), launch);
    REQUIRE(id != NO_OBJECT);
    std::int32_t frames = 0;
    while (!field.gone(id) && frames < 1000) {
        field.frame(id);
        ++frames;
        CHECK((frames != 1 || field.projectile(id).entity.block.x == px(250 - BLITZ_RUN_UP)));
    }

    CHECK(frames == (2 * BLITZ_RUN_UP / BLITZ_SPEED) + 1);
    CHECK(field.shots().empty());
}

TEST_CASE("a cow glides with the wind for a while and then falls straight", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId plane = pointed_at(field, Weapon::BOVINE_BLITZ, 250, 150);
    REQUIRE(plane != NO_OBJECT);
    field.frame(plane);
    field.fire_key(plane);
    REQUIRE(field.shots().size() == 2);
    const ObjectId cow = field.shots().back();
    EntityBlock& entity = field.projectile(cow).entity.block;
    CHECK(entity.wind_scale != Fixed{});
    entity.speed_x = px(1);
    for (std::int32_t frame = 1; frame < COW_GLIDE_FRAMES; ++frame) {
        field.frame(cow);
    }

    CHECK(entity.speed_x == px(1));
    field.frame(cow);
    CHECK(entity.speed_x == Fixed{});
    CHECK(entity.wind_scale == Fixed{});
    CHECK(field.hit(cow, field.landscape, HitSide::DOWN));
    field.frame(cow);
    CHECK(field.gone(cow));
    CHECK(blasts_of(field).size() == 1);
}

TEST_CASE("the Crate Strike brings five crates of different weapons, side by side", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = pointed_at(field, Weapon::CRATE_STRIKE, 250, 150);
    REQUIRE(id != NO_OBJECT);
    field.frame(id);
    CHECK(field.gone(id));
    const auto crates = all<Crate>(field);
    REQUIRE(crates.size() == static_cast<std::size_t>(STRIKE_CRATES));
    std::vector<Weapon> held;
    for (std::size_t index = 0; index < crates.size(); ++index) {
        const Crate& crate = *crates[index];
        CHECK(crate.entity.block.x == px(250 + ((static_cast<std::int32_t>(index) - 2) * STRIKE_CRATE_GAP)));
        CHECK(crate.block.contents.kind == CrateKind::WEAPON);
        CHECK(crate.block.contents.amount == 1);
        held.push_back(crate.block.contents.weapon);
    }

    std::ranges::sort(held);
    CHECK(std::ranges::adjacent_find(held) == held.end());
}

// ---- the Teleport Gun, the Teleswap and the Teleshield ----

TEST_CASE("a worm comes out at the last place on its bolt's way where it fits", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    field.worm(1, 1).block.probe_layers = layer_bit(Layer::LANDSCAPE);
    LaunchParams launch = Field::launch_at(60, GROUND - 20);
    launch.speed_x = px(15);
    const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TELEPORT_GUN)).shots, launch);
    REQUIRE(id != NO_OBJECT);
    CHECK(field.flight(id) == Flight::TELEPORT_BOLT);
    field.frame(id);
    CHECK(field.block(id).surfaced == 1);
    CHECK(field.block(id).dig_x == field.projectile(id).entity.block.x);
    // Close over the land it comes out a little higher.
    field.projectile(id).entity.block.y = px(GROUND + 2);
    field.frame(id);
    CHECK(field.block(id).dig_y < px(GROUND));
    CHECK(field.block(id).dig_y >= px(GROUND + 2 - BOLT_LIFT));
    // Inside the land it doesn't fit.
    const Fixed fits = field.block(id).dig_y;
    field.projectile(id).entity.block.y = px(GROUND + 20);
    field.frame(id);
    CHECK(field.block(id).dig_y == fits);
    CHECK(field.hit(id, field.landscape, HitSide::RIGHT));
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(blasts_of(field).empty());
    CHECK(field.worm(1, 1).block.target_x == field.block(id).dig_x.raw());
    CHECK(field.worm(1, 1).block.target_y == fits.raw());
}

TEST_CASE("a bolt that found no place, or has no worm, moves nobody", "[clan wars weapons][bt weapons]") {
    for (const bool worm_gone : {false, true}) {
        CAPTURE(worm_gone);
        Field field = in_play();
        // In a gap too low for a worm, its own clear of the land.
        field.place_worm(1, 1, 200, 100);
        field.worm(1, 1).block.probe_layers = layer_bit(Layer::LANDSCAPE);
        field.worm(1, 1).entity.block.shape = testing::SQUARE_SHAPE;
        field.solid(40, 80, 80, 100);
        field.solid(40, 101, 80, 120);
        const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TELEPORT_GUN)).shots,
                                       Field::launch_at(60, 100));
        REQUIRE(id != NO_OBJECT);
        field.block(id).launch.worm = worm_gone ? 7 : 1;
        field.frame(id);
        REQUIRE_FALSE(field.gone(id));
        CHECK(field.block(id).surfaced == 0);
        set_shot_state(field.projectile(id).entity.block, ProjectileState::EXPLODING);
        field.frame(id);
        CHECK(field.gone(id));
        CHECK(field.worm(1, 1).entity.block.x == px(200));
    }

    // Nor does it look for one in the water, where it goes out.
    Field sunk = in_play();
    sunk.state.data.frame.water_level = 100;
    const ObjectId wet =
        sunk.drop(weapon_settings<LaunchSettings>(weapon_of(Weapon::TELEPORT_GUN)).shots, Field::launch_at(60, 120));
    REQUIRE(wet != NO_OBJECT);
    sunk.projectile(wet).entity.block.drowned = 1;
    sunk.frame(wet);
    CHECK(sunk.block(wet).surfaced == 0);
    sunk.frame(wet);
    CHECK(sunk.gone(wet));
}

TEST_CASE("the Teleswap changes the worm in play and a team-mate round", "[clan wars weapons][bt weapons]") {
    Field field = pairs();
    CHECK(may_point(field, Weapon::TELESWAP, 1, 200, GROUND - 1));
    CHECK_FALSE(may_point(field, Weapon::TELESWAP, 1, 30, GROUND - 1));
    CHECK_FALSE(may_point(field, Weapon::TELESWAP, 1, 440, GROUND - 1));
    CHECK_FALSE(may_point(field, Weapon::TELESWAP, 0, 200, GROUND - 1));
    // Nor with one that is dead.
    Field dying = pairs();
    dying.worm(1, 2).entity.block.state = std::to_underlying(WormState::DEAD);
    CHECK_FALSE(may_point(dying, Weapon::TELESWAP, 1, 200, GROUND - 1));
    const ObjectId id = pointed_at(field, Weapon::TELESWAP, 200, GROUND - 1);
    REQUIRE(id != NO_OBJECT);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(field.worm(1, 1).entity.block.x == px(200));
    CHECK(field.worm(1, 2).entity.block.x == px(30));
    CHECK(queued(field, BtSound::TELEPORT_ZAP) == 2);

    // The mate gone in the meantime, nothing happens.
    Field alone = pairs();
    const ObjectId late = pointed_at(alone, Weapon::TELESWAP, 200, GROUND - 1);
    REQUIRE(late != NO_OBJECT);
    alone.place_worm(1, 2, 300, GROUND - 1);
    alone.frame(late);
    CHECK(alone.gone(late));
    CHECK(alone.worm(1, 1).entity.block.x == px(30));

    // Nor when its own worm is.
    Field left = pairs();
    const ObjectId orphan = pointed_at(left, Weapon::TELESWAP, 200, GROUND - 1);
    REQUIRE(orphan != NO_OBJECT);
    left.block(orphan).launch.worm = 7;
    left.frame(orphan);
    CHECK(left.gone(orphan));
    CHECK(left.worm(1, 2).entity.block.x == px(200));
}

TEST_CASE("a Teleshield keeps all harm but water's from its worm until its next turn",
          "[clan wars weapons][bt weapons]") {
    Field field = pairs();
    CHECK(may_point(field, Weapon::TELESHIELD, 1, 200, GROUND - 1));
    CHECK(may_point(field, Weapon::TELESHIELD, 1, 30, GROUND - 1));
    CHECK_FALSE(may_point(field, Weapon::TELESHIELD, 1, 440, GROUND - 1));
    const ObjectId id = pointed_at(field, Weapon::TELESHIELD, 200, GROUND - 1);
    REQUIRE(id != NO_OBJECT);
    field.frame(id);
    CHECK(field.gone(id));
    CHECK(queued(field, BtSound::SHIELD_UP) == 1);
    CHECK(shielded(field.state, field.worm(1, 2).block));
    CHECK_FALSE(shielded(field.state, field.worm(1, 1).block));
    push(field, field.worm_id(1, 2), 40);
    CHECK(field.record(1, 2).health == 100);
    push(field, field.worm_id(1, 1), 40);
    CHECK(field.record(1, 1).health == 60);

    drop_shield(field.state, field.worm(1, 2).block);
    CHECK_FALSE(shielded(field.state, field.worm(1, 2).block));

    // Nobody there any more, nobody is shielded; and a WA match has none.
    const ObjectId late = pointed_at(field, Weapon::TELESHIELD, 330, GROUND - 1);
    REQUIRE(late != NO_OBJECT);
    field.frame(late);
    CHECK_FALSE(shielded(field.state, field.worm(1, 1).block));
    field.state.bt.shields.at(0).at(0) = 1;
    field.state.setup.bt.on = false;
    CHECK_FALSE(shielded(field.state, field.worm(1, 1).block));
    drop_shield(field.state, field.worm(1, 1).block);
    CHECK(field.state.bt.shields.at(0).at(0) == 1);
}

// ---- close combat ----

TEST_CASE("a Knock-Out puts the worm in front to sleep", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    field.worm(1, 1).block.facing = 1;
    use(field, Weapon::KNOCK_OUT);
    CHECK(field.state.bt.asleep.at(1).at(0) == 0);
    // Behind it, too high, and shielded, it is out of harm's way.
    field.place_worm(2, 1, 20, GROUND - 1);
    use(field, Weapon::KNOCK_OUT);
    field.place_worm(2, 1, 45, GROUND - 40);
    use(field, Weapon::KNOCK_OUT);
    field.place_worm(2, 1, 45, GROUND - 1);
    field.state.bt.shields.at(1).at(0) = 1;
    use(field, Weapon::KNOCK_OUT);
    CHECK(field.state.bt.asleep.at(1).at(0) == 0);
    field.state.bt.shields.at(1).at(0) = 0;
    use(field, Weapon::KNOCK_OUT);
    CHECK(field.state.bt.asleep.at(1).at(0) == 1);
    CHECK(field.health(2) == 100);
    CHECK(queued(field, BtSound::KNOCK_OUT) == 1);
    // Each of the five swings was heard.
    CHECK(std::ranges::count(field.events.told<SoundQueued>(),
                             wh::ids::Sound{wh::ids::EffectSample::BASEBALL_BAT_RELEASE}, &SoundQueued::sound) == 5);
}

TEST_CASE("a sleeping worm misses its turn while a team-mate can play", "[clan wars weapons][bt weapons]") {
    Field field = pairs();
    MatchState& state = field.state;
    CHECK_FALSE(sleeps_through(state, 1, 1, true));
    CHECK_FALSE(sleeps_through(state, 1, 0, true));
    CHECK_FALSE(sleeps_through(state, 1, 9, true));
    state.bt.asleep.at(0).at(0) = 1;
    // Select Worm passes it over and leaves it asleep.
    CHECK(sleeps_through(state, 1, 1, false));
    CHECK(state.bt.asleep.at(0).at(0) == 1);
    CHECK(sleeps_through(state, 1, 1, true));
    CHECK(state.bt.asleep.at(0).at(0) == 0);

    // The last one standing plays, and is awake.
    state.bt.asleep.at(0).at(0) = 1;
    field.record(1, 2).health = 0;
    CHECK_FALSE(sleeps_through(state, 1, 1, true));
    CHECK(state.bt.asleep.at(0).at(0) == 0);

    state.bt.asleep.at(0).at(0) = 1;
    state.setup.bt.on = false;
    CHECK_FALSE(sleeps_through(state, 1, 1, true));
}

TEST_CASE("The Equaliser shares two worms' health out, the odd point lost", "[clan wars weapons][bt weapons]") {
    for (const auto& [own, other] : {std::pair{31, 100}, std::pair{100, 31}, std::pair{50, 50}}) {
        CAPTURE(own, other);
        Field field = in_play();
        field.worm(1, 1).block.facing = 1;
        field.place_worm(2, 1, 60, GROUND - 1);
        field.record(1, 1).health = own;
        field.record(2, 1).health = other;
        use(field, Weapon::EQUALISER);
        const std::int32_t share = std::abs(own - other) / 2;
        CHECK(field.health(1) == own + (own < other ? share : -share));
        CHECK(field.health(2) == other + (own < other ? -share : share));
        CHECK(queued(field, BtSound::EQUALISE) == 1);
        REQUIRE(field.shots().size() == 1);
        const ObjectId beam = field.shots().front();
        CHECK(field.flight(beam) == Flight::SHOWN);
        CHECK(field.block(beam).launch.target_x == px(60));
        for (std::int32_t frame = 0; frame < SHOWN_FRAMES; ++frame) {
            field.frame(beam);
        }

        CHECK(field.gone(beam));
    }

    // Nobody in front, or a shielded one, and nothing happens.
    Field field = in_play();
    field.record(2, 1).health = 20;
    use(field, Weapon::EQUALISER);
    field.place_worm(2, 1, 60, GROUND - 1);
    field.worm(1, 1).block.facing = 1;
    field.state.bt.shields.at(1).at(0) = 1;
    use(field, Weapon::EQUALISER);
    CHECK(field.health(1) == 100);
    CHECK(field.shots().empty());
    CHECK(queued(field, BtSound::EQUALISE) == 0);
    CHECK(queued(field, BtSound::FIZZLE) == 2);
}

TEST_CASE("a Gravedigger digs a crate out beside a gravestone, and nothing anywhere else",
          "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    field.worm(1, 1).block.facing = 1;
    const WeaponDef& spade = weapon_of(Weapon::GRAVEDIGGER);
    CHECK(digs_at_nothing(field.state, spade, field.worm_id(1, 1)));
    CHECK_FALSE(digs_at_nothing(field.state, weapon_of(Weapon::KNOCK_OUT), field.worm_id(1, 1)));
    use(field, Weapon::GRAVEDIGGER);
    CHECK(all<Crate>(field).empty());
    const ObjectId far = grave(field, 30 + GRAVE_REACH + 1);
    CHECK(far != NO_OBJECT);
    CHECK(digs_at_nothing(field.state, spade, field.worm_id(1, 1)));
    const ObjectId stone = grave(field, 40);
    CHECK_FALSE(digs_at_nothing(field.state, spade, field.worm_id(1, 1)));
    use(field, Weapon::GRAVEDIGGER);
    const auto crates = all<Crate>(field);
    REQUIRE(crates.size() == 1);
    CHECK(crates.front()->block.contents.kind == CrateKind::WEAPON);
    // It is thrown out past the worm's reach, so that it is seen before it is
    // picked up.
    CHECK(crates.front()->entity.block.x == px(30 + 36));
    CHECK(crates.front()->entity.block.speed_y < Fixed{});
    CHECK_FALSE(field.state.objects.at(stone).removed);
    CHECK(queued(field, BtSound::DIG_GRAVE) == 1);
}

TEST_CASE("WA's Prod is no blow of Bait & Tackle's", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    CHECK(close_blow(field.state, weapon_of(Weapon::KNOCK_OUT)) == CloseBlow::KNOCK_OUT);
    CHECK(close_blow(field.state, weapon_of(Weapon::BOGGY_B)) == CloseBlow::NONE);
    CHECK(close_blow(field.state, weapon_of(Weapon::CHAINSAW)) == CloseBlow::NONE);
    field.state.setup.bt.on = false;
    CHECK(close_blow(field.state, weapon_of(Weapon::KNOCK_OUT)) == CloseBlow::NONE);
}

// ---- the Worm Charm ----

TEST_CASE("a Worm Charm brings the worms near it luck each turn, or takes it", "[clan wars weapons][bt weapons]") {
    for (const auto& [bounce, luck] : {std::pair{30, 1}, std::pair{60, -1}}) {
        CAPTURE(bounce);
        Field field = in_play();
        field.place_worm(1, 1, 200, GROUND - 1);
        const ObjectId id = left_at(field, Weapon::WORM_CHARM, 250, 3000, bounce);
        REQUIRE(id != NO_OBJECT);
        CHECK(field.flight(id) == Flight::CHARM_STANDING);
        CHECK(field.block(id).direction == luck);
        CHECK(queued(field, BtSound::CHARM) == 1);
        field.frame(id);
        CHECK(field.health(1) == 100);
        end_turn(field);
        field.frame(id);
        field.frame(id);
        CHECK(field.health(1) == 100 + (luck * CHARM_HEALTH));
        CHECK(field.health(2) == 100);
        next_turn(field, 2);
        field.frame(id);
        CHECK(field.health(1) == 100 + (luck * CHARM_HEALTH));

        // It gives no more than 200 and leaves a worm its last point, and a
        // dead one stays dead.
        end_turn(field);
        field.record(1, 1).health = luck > 0 ? CHARM_MOST_HEALTH : CHARM_HEALTH;
        field.frame(id);
        CHECK(field.health(1) == (luck > 0 ? CHARM_MOST_HEALTH : CHARM_HEALTH));
        next_turn(field, 1);
        end_turn(field);
        field.record(1, 1).health = 0;
        field.frame(id);
        CHECK(field.health(1) == 0);
    }
}

TEST_CASE("the blows of a worm near a charm are harder or softer", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    field.place_worm(1, 1, 200, GROUND - 1);
    field.manager().turn.worm = 1;
    CHECK(charmed(field, 20) == 20);
    REQUIRE(left_at(field, Weapon::WORM_CHARM, 250) != NO_OBJECT);
    CHECK(charmed(field, 20) == 20 + CHARM_DAMAGE);
    CHECK(charmed(field, 0) == 0);
    // Two bring no more than one, one of each nothing, and bad luck alone
    // leaves a blow at least 1.
    const ObjectId second = left_at(field, Weapon::WORM_CHARM, 260);
    REQUIRE(second != NO_OBJECT);
    CHECK(charmed(field, 20) == 20 + CHARM_DAMAGE);
    for (const std::int32_t x : {240, 245}) {
        REQUIRE(left_at(field, Weapon::WORM_CHARM, x, 3000, 60) != NO_OBJECT);
    }

    CHECK(charmed(field, 20) == 20);
    REQUIRE(left_at(field, Weapon::WORM_CHARM, 230, 3000, 60) != NO_OBJECT);
    CHECK(charmed(field, 20) == 20 - CHARM_DAMAGE);
    CHECK(charmed(field, 3) == 1);

    // Away from them, between turns and in a WA match a blow is as it was.
    field.place_worm(1, 1, 30, GROUND - 1);
    CHECK(charmed(field, 20) == 20);
    field.place_worm(1, 1, 200, GROUND - 1);
    end_turn(field);
    CHECK(charmed(field, 20) == 20);
    next_turn(field, 1);
    field.state.setup.bt.on = false;
    CHECK(charmed(field, 20) == 20);
}

TEST_CASE("a charm breaks with its strength gone, and sinks without a blast", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    const ObjectId id = left_at(field, Weapon::WORM_CHARM, 250);
    REQUIRE(id != NO_OBJECT);
    push(field, id, CHARM_STRENGTH - 1);
    field.frame(id);
    CHECK_FALSE(field.gone(id));
    push(field, id, 1);
    field.frame(id);
    CHECK(field.gone(id));

    Field sunk = in_play();
    const ObjectId wet = left_at(sunk, Weapon::WORM_CHARM, 250);
    REQUIRE(wet != NO_OBJECT);
    sunk.projectile(wet).entity.block.drowned = 1;
    sunk.frame(wet);
    CHECK(sunk.gone(wet));
    CHECK(blasts_of(sunk).empty());
}

TEST_CASE("a gravestone out of the spade's reach is no use to it", "[clan wars weapons][bt weapons]") {
    for (const auto& [x, y, removed] : {std::tuple{30, GROUND - 100, false}, std::tuple{30, GROUND - 1, true}}) {
        CAPTURE(x, y, removed);
        Field field = in_play();
        Gravestone stone{};
        stone.entity.block = new_entity_block(field.state, Layer::GRAVESTONES, testing::PIXEL_SHAPE);
        stone.entity.block.x = px(x);
        stone.entity.block.y = px(y);
        const ObjectId id = field.state.objects.add(field.root, stone);
        if (removed) {
            field.state.objects.remove(id);
        }

        CHECK(digs_at_nothing(field.state, weapon_of(Weapon::GRAVEDIGGER), field.worm_id(1, 1)));
    }
}

TEST_CASE("under a roof the Crate Strike's crates drop without parachutes", "[clan wars weapons][bt weapons]") {
    Field field = in_play();
    field.state.setup.has_border = true;
    field.solid(0, 0, SIDE, 40);
    const ObjectId id = pointed_at(field, Weapon::CRATE_STRIKE, 250, 100);
    REQUIRE(id != NO_OBJECT);
    field.frame(id);
    const auto crates = all<Crate>(field);
    REQUIRE(crates.size() == static_cast<std::size_t>(STRIKE_CRATES));
    for (const Crate* const crate : crates) {
        CHECK(crate->entity.block.y >= Fixed{});
    }
}
