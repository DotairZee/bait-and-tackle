// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's kinds' built-in definitions (setup/bt_weapon_defaults.hh):
// each is one of WA's weapons with a few things changed, built only in a Bait
// & Tackle match.
#include <setup/bt_weapon_defaults.hh>
#include <setup/weapon_defaults.hh>
#include <weapons/chain.hh>
#include <weapons/homing_shot.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/traits.hh>
#include <weapons/weapon_settings.hh>
#include <worms/worm_weapons.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/sim/setup/weapon_table.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/settings_block.hh>
#include <wh/sim/state/shot_looks.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <tuple>
#include <utility>

using namespace wh::sim;
using namespace wh::sim::setup::weapon_defaults;
using wh::sim::setup::build_weapon_table;

namespace {

// WA's built-in table and Bait & Tackle's made from it.
struct Tables {
    std::unique_ptr<std::array<WeaponDef, WEAPON_COUNT>> wa = std::make_unique<std::array<WeaponDef, WEAPON_COUNT>>();
    std::unique_ptr<std::array<WeaponDef, BT_KIND_COUNT>> bt = std::make_unique<std::array<WeaponDef, BT_KIND_COUNT>>();

    Tables() {
        fill_defaults(*wa, {});
        fill_bt_defaults(*bt, *wa, {});
    }

    [[nodiscard]] const WeaponDef& wa_weapon(Weapon kind) const { return (*wa)[wh::ids::weapon_index(kind)]; }

    [[nodiscard]] const WeaponDef& bt_weapon(Weapon kind) const { return (*bt)[wh::ids::bt_weapon_index(kind)]; }
};

ShotSet shots_of(const WeaponDef& weapon) { return weapon_settings<LaunchSettings>(weapon).shots; }

// Two shots with every setting the same.
bool same_shot(const ShotConfig& one, const ShotConfig& other) {
    using Bytes = std::array<std::byte, sizeof(ShotConfig)>;
    return std::bit_cast<Bytes>(one) == std::bit_cast<Bytes>(other);
}

}  // namespace

TEST_CASE("the Homing Cluster is the Cluster Bomb whose bomblets turn toward the target", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& homing = tables.bt_weapon(Weapon::HOMING_CLUSTER_BOMB);
    const WeaponDef& cluster = tables.wa_weapon(Weapon::CLUSTER_BOMB);
    CHECK(homing.hotkey_group == cluster.hotkey_group);
    CHECK(homing.aim_style == AimStyle::AIMED);
    CHECK(shots_of(homing).first_shot.sprite == shots_of(cluster).first_shot.sprite);
    // Worms 2's weapon file: a blast of 50, five bomblets of 25.
    CHECK(shots_of(homing).first_shot.explosion_size == 50);
    CHECK(shots_of(homing).first_shot.explosion_push_percent == 100);
    CHECK(shots_of(homing).first_shot.explosion_drop_percent == 0);
    CHECK(shots_of(homing).fragments[fragment::COUNT] == 5);
    CHECK(shots_of(homing).fragments[fragment::SPEED_PERCENT] == 50);
    CHECK(shots_of(homing).fragments[fragment::TURN_DEGREES] == 15);

    ShotConfig bomblet = shots_of(homing).second_shot;
    CHECK(bomblet.flight == Flight::HOMING);
    CHECK(bomblet.explosion_size == 25);
    CHECK(bomblet.explosion_push_percent == 100);
    CHECK(homing_of(bomblet) == Homing::STRAIGHT);
    CHECK(homing_delay_ms(bomblet) == 200);
    CHECK(homing_left_ms(bomblet) == 500);

    // Its worm marks a target, then throws it with the power it charges.
    const WeaponTraits traits = weapon_traits(homing);
    CHECK(traits.aims_at_point == 1);
    CHECK(traits.charges_power == 1);
    CHECK(traits.shows_fuse == 1);
}

TEST_CASE("the Homing Air-Strike is the Air Strike whose missiles turn toward the target", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& homing = tables.bt_weapon(Weapon::HOMING_AIR_STRIKE);
    const AirStrikeWeapon strike = strike_settings(homing);
    const AirStrikeWeapon wa_strike = strike_settings(tables.wa_weapon(Weapon::AIR_STRIKE));
    CHECK(homing.aim_style == AimStyle::TARGETED);
    CHECK(homing.hotkey_group == 6);
    // Like every strike, it cannot be called in a cavern.
    CHECK(homing.defined == 0);
    CHECK(strike.drops == wa_strike.drops);
    CHECK(strike.sound == wa_strike.sound);

    ShotConfig missile = drop_shots(strike).first_shot;
    CHECK(missile.flight == Flight::HOMING);
    CHECK(missile.explosion_size == 30);
    CHECK(missile.explosion_push_percent == 100);
    CHECK(missile.explosion_drop_percent == 15);
    CHECK(homing_delay_ms(missile) == 50);
    CHECK(homing_left_ms(missile) == 4750);
    CHECK(weapon_traits(homing).aims_at_point == 1);
}

TEST_CASE("the Cloned Sheep lets go a herd as the Mad Cows do, each one the Sheep", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& cloned = tables.bt_weapon(Weapon::CLONED_SHEEP);
    const WeaponDef& mad_cow = tables.wa_weapon(Weapon::MAD_COW);
    CHECK(cloned.hotkey_group == 11);
    CHECK(cloned.aim_style == AimStyle::PLACED);
    CHECK(placed_type(cloned) == placed_type(mad_cow));
    CHECK(same_shot(shots_of(cloned).first_shot, shots_of(tables.wa_weapon(Weapon::SHEEP)).first_shot));
    CHECK(shots_of(cloned).first_shot.explosion_size == 75);
    CHECK(weapon_traits(cloned).detonates == 1);
}

TEST_CASE("only a Bait & Tackle match builds Bait & Tackle's table", "[setup][bt weapons]") {
    const auto settings = std::make_unique<SettingsBlock>();
    const auto match = std::make_unique<MatchState>();
    REQUIRE(build_weapon_table(*settings, *match));
    CHECK(weapon_def(match->setup, Weapon::HOMING_CLUSTER_BOMB) == WeaponDef{});
    CHECK(match->setup.bt.weapons[0] == WeaponDef{});

    match->setup.bt.on = true;
    match->setup.bt.rows[wh::ids::bt_weapon_index(Weapon::BOOMERANG)].crates = 3;
    REQUIRE(build_weapon_table(*settings, *match));
    CHECK(weapon_def(match->setup, Weapon::BOOMERANG).drop_weight == 60);
    CHECK(weapon_def(match->setup, Weapon::HOMING_CLUSTER_BOMB).aim_style == AimStyle::AIMED);
    CHECK(weapon_def(match->setup, Weapon::CLONED_SHEEP).aim_style == AimStyle::PLACED);
}

TEST_CASE("the Buffalo of Lies is let go as the Sheep is and charges six times without jumping",
          "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& buffalo = tables.bt_weapon(Weapon::BUFFALO_OF_LIES);
    const WeaponDef& sheep = tables.wa_weapon(Weapon::SHEEP);
    CHECK(buffalo.aim_style == sheep.aim_style);
    CHECK(buffalo.hotkey_group == 11);
    const ShotConfig shot = shots_of(buffalo).first_shot;
    CHECK(shot.flight == Flight::WALKING);
    CHECK(shot.explosion_size == 32);
    CHECK(shot.bounces_left == 6);
    CHECK(shot.detonation == Detonation::NONE);
    CHECK(shot.bounce_explosion_push == -1);  // blows up where it is stuck
    CHECK(shot.sprite == std::to_underlying(wh::ids::BtSprite::BUFFALO));
    CHECK_FALSE(takes_to_the_air(shot));
    CHECK(weapon_traits(buffalo).detonates == 0);
}

TEST_CASE("the Sticky Grenade is thrown as the Grenade is and sticks", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& sticky = tables.bt_weapon(Weapon::STICKY_GRENADE);
    const WeaponDef& grenade = tables.wa_weapon(Weapon::GRENADE);
    CHECK(sticky.aim_style == grenade.aim_style);
    CHECK(sticky.hotkey_group == grenade.hotkey_group);
    ShotConfig expected = shots_of(grenade).first_shot;
    expected.flight = Flight::STICKY;
    expected.sprite = std::to_underlying(wh::ids::BtSprite::STICKY);
    expected.explosion_size = 45;
    CHECK(same_shot(shots_of(sticky).first_shot, expected));
    CHECK(weapon_traits(sticky).shows_fuse == weapon_traits(grenade).shows_fuse);
    CHECK(weapon_traits(sticky).shows_bounce == weapon_traits(grenade).shows_bounce);
}

TEST_CASE("the Boomerang is thrown as the Grenade is, harmless, and turns back", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& boomerang = tables.bt_weapon(Weapon::BOOMERANG);
    const WeaponDef& grenade = tables.wa_weapon(Weapon::GRENADE);
    CHECK(boomerang.aim_style == grenade.aim_style);
    ShotConfig expected = shots_of(grenade).first_shot;
    expected.flight = Flight::BOOMERANG;
    expected.sprite = std::to_underlying(wh::ids::BtSprite::BOOMERANG);
    expected.detonation = Detonation::RETURNS;
    expected.explosion_size = 0;
    expected.fuse_ms = 10000;
    expected.fuse_shown_ms = 0;
    expected.bounce_percent = 30;
    // It whirls in flight, a loop of its own.
    expected.flight_sound = 0x10000 | wh::ids::FIRST_BT_SOUND;
    CHECK(same_shot(shots_of(boomerang).first_shot, expected));
    // Its power is charged; no fuse or bounce is set for it, and its worm can
    // turn it back.
    const WeaponTraits traits = weapon_traits(boomerang);
    CHECK(traits.charges_power == 1);
    CHECK(traits.shows_fuse == 0);
    CHECK(traits.shows_bounce == 0);
    CHECK(traits.detonates == 1);
}

TEST_CASE("the Black Hole Grenade is thrown as the Grenade is, heavier, and opens where it rests",
          "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& hole = tables.bt_weapon(Weapon::BLACK_HOLE_GRENADE);
    const WeaponDef& grenade = tables.wa_weapon(Weapon::GRENADE);
    CHECK(hole.aim_style == grenade.aim_style);
    ShotConfig expected = shots_of(grenade).first_shot;
    expected.flight = Flight::BLACK_HOLE;
    expected.sprite = std::to_underlying(wh::ids::BtSprite::BLACK_HOLE);
    expected.detonation = Detonation::NONE;
    expected.explosion_size = 0;
    expected.gravity_percent = expected.gravity_percent * 3 / 2;
    expected.fuse_ms = 10000;
    expected.fuse_shown_ms = 0;
    CHECK(same_shot(shots_of(hole).first_shot, expected));
    // Its power is charged and its bounce set as the Grenade's are; no fuse is
    // set for it, and the fire key does nothing to it.
    const WeaponTraits traits = weapon_traits(hole);
    CHECK(traits.charges_power == 1);
    CHECK(traits.shows_bounce == 1);
    CHECK(traits.shows_fuse == 0);
    CHECK(traits.detonates == 0);
}

TEST_CASE("the Sentry Gun is set down as Dynamite is and stands guard where it rests", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& gun = tables.bt_weapon(Weapon::SENTRY_GUN);
    const WeaponDef& dynamite = tables.wa_weapon(Weapon::DYNAMITE);
    CHECK(gun.aim_style == dynamite.aim_style);
    CHECK(gun.retreat_time == dynamite.retreat_time);
    ShotConfig expected = shots_of(dynamite).first_shot;
    expected.flight = Flight::SENTRY;
    expected.sprite = std::to_underlying(wh::ids::BtSprite::SENTRY);
    expected.detonation = Detonation::NONE;
    expected.explosion_size = 20;
    expected.fuse_ms = 10000;
    expected.fuse_shown_ms = 0;
    expected.flight_sound = 0;
    expected.trail_kind = 0;
    CHECK(same_shot(shots_of(gun).first_shot, expected));
    // Set down at Dynamite's small push, with no fuse or bounce to choose.
    const WeaponTraits traits = weapon_traits(gun);
    CHECK(traits.charges_power == 0);
    CHECK(traits.shows_fuse == 0);
    CHECK(traits.shows_bounce == 0);
    CHECK(traits.detonates == 0);
}

TEST_CASE("what is set down for turns is set down as Dynamite is", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& dynamite = tables.wa_weapon(Weapon::DYNAMITE);
    for (const auto& [kind, flight, sprite, blast] :
         {std::tuple{Weapon::WORSHIP, Flight::TOTEM, wh::ids::BtSprite::TOTEM, 25},
          std::tuple{Weapon::ELECTROMAGNET, Flight::MAGNET, wh::ids::BtSprite::MAGNET_ATTRACT, 45},
          std::tuple{Weapon::UNWANTED_PRESENT, Flight::PRESENT, wh::ids::BtSprite::PRESENT, 0}}) {
        CAPTURE(kind);
        const WeaponDef& weapon = tables.bt_weapon(kind);
        CHECK(weapon.aim_style == dynamite.aim_style);
        CHECK(weapon.retreat_time == dynamite.retreat_time);
        const ShotConfig shot = shots_of(weapon).first_shot;
        CHECK(shot.flight == flight);
        CHECK(shot.sprite == std::to_underlying(sprite));
        CHECK(shot.explosion_size == blast);
        CHECK(shot.detonation == Detonation::NONE);
        CHECK(aim_glyph(weapon) == aim_glyph(dynamite));
        CHECK(weapon_traits(weapon).detonates == 0);
        // The magnet's bounce setting is which way it works, and the present's
        // fuse setting its turns; nothing else has a setting.
        CHECK(weapon_traits(weapon).shows_bounce == (kind == Weapon::ELECTROMAGNET ? 1 : 0));
        CHECK(weapon_traits(weapon).shows_fuse == (kind == Weapon::UNWANTED_PRESENT ? 1 : 0));
    }
}

TEST_CASE("the Dodgy Phone Battery is thrown as the Grenade is, harmless itself", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& battery = tables.bt_weapon(Weapon::PHONE_BATTERY);
    const WeaponDef& grenade = tables.wa_weapon(Weapon::GRENADE);
    ShotConfig expected = shots_of(grenade).first_shot;
    expected.flight = Flight::BATTERY;
    expected.sprite = std::to_underlying(wh::ids::BtSprite::PHONE_BATTERY);
    expected.detonation = Detonation::NONE;
    expected.explosion_size = 0;
    expected.fuse_ms = 10000;
    expected.fuse_shown_ms = 0;
    expected.bounce_percent = 30;
    CHECK(same_shot(shots_of(battery).first_shot, expected));
    CHECK(weapon_traits(battery).charges_power == 1);
    CHECK(weapon_traits(battery).shows_fuse == 0);
    CHECK(aim_glyph(battery) == aim_glyph(grenade));
}

TEST_CASE("Marked for Death, Steal and the Lightning Strike act once where the cursor points", "[setup][bt weapons]") {
    const Tables tables;
    for (const auto& [kind, flight] :
         {std::pair{Weapon::MARKED_FOR_DEATH, Flight::MARK}, std::pair{Weapon::STEAL, Flight::STEAL},
          std::pair{Weapon::LIGHTNING_STRIKE, Flight::LIGHTNING}}) {
        CAPTURE(kind);
        const WeaponDef& weapon = tables.bt_weapon(kind);
        CHECK(weapon.aim_style == AimStyle::TARGETED);
        CHECK(strike_settings(weapon).drops == 1);
        CHECK(drop_shots(strike_settings(weapon)).first_shot.flight == flight);
        CHECK(weapon_traits(weapon).aims_at_point == 1);
    }
}

TEST_CASE("the Emergency Teleport is used where its worm stands", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& weapon = tables.bt_weapon(Weapon::EMERGENCY_TELEPORT);
    CHECK(weapon.aim_style == AimStyle::IN_PLACE);
    CHECK(weapon.type == std::to_underlying(InPlaceType::EMERGENCY_TELEPORT));
    CHECK(weapon_traits(weapon).aims_at_point == 0);
}

TEST_CASE("each weapon launched from the hand has its own shot, blast and turn", "[setup][bt weapons]") {
    struct Launched {
        Weapon weapon;
        Weapon like;  // WA's weapon it is made from
        Flight flight;
        std::int32_t blast;
        std::int32_t ends_turn;
    };

    constexpr std::array EACH{
        Launched{.weapon = Weapon::SHEEP_ON_A_ROPE,
                 .like = Weapon::SHEEP,
                 .flight = Flight::WALKING,
                 .blast = 65,
                 .ends_turn = 1},
        Launched{.weapon = Weapon::WHOOPSIE_CUSHION,
                 .like = Weapon::GRENADE,
                 .flight = Flight::WHOOPSIE,
                 .blast = 20,
                 .ends_turn = 1},
        Launched{.weapon = Weapon::TELEPORT_GUN,
                 .like = Weapon::BAZOOKA,
                 .flight = Flight::TELEPORT_BOLT,
                 .blast = 0,
                 .ends_turn = 0},
        Launched{.weapon = Weapon::WORM_CHARM,
                 .like = Weapon::DYNAMITE,
                 .flight = Flight::CHARM,
                 .blast = 0,
                 .ends_turn = 0},
        Launched{
            .weapon = Weapon::DRONE, .like = Weapon::DYNAMITE, .flight = Flight::DRONE, .blast = 0, .ends_turn = 0},
        Launched{.weapon = Weapon::TASTY_WORM_LICK,
                 .like = Weapon::BAZOOKA,
                 .flight = Flight::STICKY,
                 .blast = 20,
                 .ends_turn = 1},
        Launched{.weapon = Weapon::WORM_STINGER,
                 .like = Weapon::BAZOOKA,
                 .flight = Flight::STINGER,
                 .blast = 0,
                 .ends_turn = 1},
        Launched{.weapon = Weapon::CANNED_HEAT,
                 .like = Weapon::GRENADE,
                 .flight = Flight::BALLISTIC,
                 .blast = 30,
                 .ends_turn = 1},
        Launched{.weapon = Weapon::HAILEYS_COMET,
                 .like = Weapon::GRENADE,
                 .flight = Flight::BEACON,
                 .blast = 60,
                 .ends_turn = 1},
        Launched{
            .weapon = Weapon::DICE_BOMB, .like = Weapon::GRENADE, .flight = Flight::DICE, .blast = 0, .ends_turn = 1},
        Launched{.weapon = Weapon::VOODOO_DOLL,
                 .like = Weapon::GRENADE,
                 .flight = Flight::VOODOO,
                 .blast = 0,
                 .ends_turn = 1},
        Launched{
            .weapon = Weapon::FLARE, .like = Weapon::DYNAMITE, .flight = Flight::FLARE, .blast = 0, .ends_turn = 0},
        Launched{.weapon = Weapon::EMP_GRENADE,
                 .like = Weapon::GRENADE,
                 .flight = Flight::BALLISTIC,
                 .blast = 0,
                 .ends_turn = 1},
    };
    const Tables tables;
    for (const Launched& each : EACH) {
        CAPTURE(each.weapon);
        const WeaponDef& weapon = tables.bt_weapon(each.weapon);
        const WeaponDef& like = tables.wa_weapon(each.like);
        CHECK(weapon.aim_style == like.aim_style);
        CHECK(aim_glyph(weapon) == aim_glyph(like));
        CHECK(shots_of(weapon).first_shot.flight == each.flight);
        CHECK(shots_of(weapon).first_shot.explosion_size == each.blast);
        CHECK(weapon.ends_turn == each.ends_turn);
        CHECK(weapon.starts_retreat == each.ends_turn);
    }
}

TEST_CASE("the Tasty Worm Lick and the Worm Stinger are chains charged as the Bazooka is", "[setup][bt weapons]") {
    const Tables tables;
    for (const auto& [kind, length] : {std::pair{Weapon::TASTY_WORM_LICK, 6}, std::pair{Weapon::WORM_STINGER, 4}}) {
        CAPTURE(kind);
        const WeaponDef& weapon = tables.bt_weapon(kind);
        CHECK(weapon_traits(weapon).charges_power == 1);
        CHECK(weapon_traits(weapon).shows_fuse == 0);
        const ShotSet shots = shots_of(weapon);
        CHECK(shots.fixed_power_percent == 0);
        CHECK(shots.fragments[fragment::KIND] == std::to_underlying(Fragments::CHAIN));
        CHECK(shots.fragments[chain_fragment::LEFT] == length - 1);
        CHECK(shots.first_shot.hits == 0);
        CHECK(shots.first_shot.wind_percent == 0);
        CHECK(shots.first_shot.gravity_percent == 100);
    }
}

TEST_CASE("the weapons aimed with the cursor each act once at the point", "[setup][bt weapons]") {
    const Tables tables;
    for (const auto& [kind, flight] :
         {std::pair{Weapon::WINGED_MONKEY, Flight::MONKEY}, std::pair{Weapon::BOGGY_B, Flight::SWINGER},
          std::pair{Weapon::BOVINE_BLITZ, Flight::COW_PLANE}, std::pair{Weapon::TELESWAP, Flight::SWAP},
          std::pair{Weapon::TELESHIELD, Flight::SHIELD}, std::pair{Weapon::CRATE_STRIKE, Flight::CRATE_DROP},
          std::pair{Weapon::W1_ROCKET, Flight::ROCKET_WAITING}}) {
        CAPTURE(kind);
        const WeaponDef& weapon = tables.bt_weapon(kind);
        CHECK(weapon.aim_style == AimStyle::TARGETED);
        CHECK(strike_settings(weapon).drops == 1);
        CHECK(drop_shots(strike_settings(weapon)).first_shot.flight == flight);
        CHECK(weapon_traits(weapon).aims_at_point == 1);
        // Only the W1 Rocket has a setting: the turns it waits.
        CHECK(weapon_traits(weapon).shows_fuse == (kind == Weapon::W1_ROCKET ? 1 : 0));
        CHECK(weapon_traits(weapon).shows_bounce == 0);
    }
}

TEST_CASE("only what a plane brings sounds like one", "[setup][bt weapons]") {
    const Tables tables;
    const auto call = [&tables](Weapon kind) { return strike_settings(tables.bt_weapon(kind)).sound; };
    for (const Weapon kind : {Weapon::OMG_STRIKE, Weapon::MARKED_FOR_DEATH, Weapon::STEAL, Weapon::LIGHTNING_STRIKE,
                              Weapon::WINGED_MONKEY, Weapon::BOGGY_B, Weapon::TELESWAP, Weapon::TELESHIELD}) {
        CAPTURE(kind);
        CHECK(call(kind) == 0);
    }

    const std::int32_t plane = table_sound_id(wh::ids::EffectSample::AIR_STRIKE);
    CHECK(call(Weapon::BOVINE_BLITZ) == plane);
    CHECK(call(Weapon::POISON_STRIKE) == plane);
    CHECK(call(Weapon::BUNKER_BUSTER) == plane);
    CHECK(call(Weapon::W1_ROCKET) == table_sound_id(wh::ids::EffectSample::COMMUNICATOR));
}

TEST_CASE("a cushion, a can and a buffalo are heard as themselves", "[setup][bt weapons]") {
    using wh::ids::BtSound;
    const Tables tables;
    const auto id_of = [](BtSound sound) { return table_sound_id(wh::ids::bt_effect(sound)); };
    CHECK(bounce_sound(shots_of(tables.bt_weapon(Weapon::WHOOPSIE_CUSHION)).first_shot) ==
          id_of(BtSound::WHOOPSIE_BOUNCE));
    CHECK(bounce_sound(shots_of(tables.bt_weapon(Weapon::CANNED_HEAT)).first_shot) == id_of(BtSound::CAN_CLATTER));
    CHECK(shots_of(tables.bt_weapon(Weapon::BUFFALO_OF_LIES)).fragments[fragment::SOUND] ==
          id_of(BtSound::BUFFALO_SNORT));
}

TEST_CASE("the weapons of close combat are the Prod with another blow", "[setup][bt weapons]") {
    const Tables tables;
    const WeaponDef& prod = tables.wa_weapon(Weapon::PROD);
    CHECK(weapon_settings<ProdSettings>(prod).blow == CloseBlow::NONE);
    for (const auto& [kind, blow] :
         {std::pair{Weapon::KNOCK_OUT, CloseBlow::KNOCK_OUT}, std::pair{Weapon::EQUALISER, CloseBlow::SHARE_HEALTH},
          std::pair{Weapon::GRAVEDIGGER, CloseBlow::DIG_GRAVE}, std::pair{Weapon::NORAS_VIRUS, CloseBlow::SNEEZE},
          std::pair{Weapon::CRACKER_JACK, CloseBlow::SNAP}}) {
        CAPTURE(kind);
        const WeaponDef& weapon = tables.bt_weapon(kind);
        CHECK(weapon.aim_style == prod.aim_style);
        CHECK(weapon.type == prod.type);
        CHECK(weapon_settings<ProdSettings>(weapon).blow == blow);
    }
}

TEST_CASE("the Mole Grenade, the Mega Mortar and the Chainsaw change a few of a WA weapon's numbers",
          "[setup][bt weapons]") {
    const Tables tables;
    const ShotSet moles = shots_of(tables.bt_weapon(Weapon::MOLE_GRENADE));
    CHECK(moles.fragments[fragment::COUNT] == 5);
    CHECK(moles.second_shot.flight == Flight::MOLE_BIT);
    CHECK(moles.second_shot.explosion_size == 30);
    CHECK(moles.second_shot.fuse_ms == 3000);

    const WeaponDef& mega = tables.bt_weapon(Weapon::MEGA_MORTAR);
    CHECK(mega.shot_limit == 3);
    CHECK(shots_of(mega).fragments[fragment::COUNT] == 3);
    CHECK(shots_of(mega).first_shot.explosion_size == 20);
    CHECK(shots_of(mega).second_shot.explosion_size == 20);

    CHECK(tables.bt_weapon(Weapon::CHAINSAW).options == (45 | FLAT_DAMAGE));
    CHECK(tables.bt_weapon(Weapon::CHAINSAW).aim_style == tables.wa_weapon(Weapon::AXE).aim_style);
}

TEST_CASE("a worm holds each weapon of Bait & Tackle's own art as the weapon it grew from", "[setup][bt weapons]") {
    const Tables tables;
    CHECK(aim_glyph(tables.bt_weapon(Weapon::BOOMERANG)) == aim_glyph(tables.wa_weapon(Weapon::GRENADE)));
    CHECK(aim_glyph(tables.bt_weapon(Weapon::STICKY_GRENADE)) == aim_glyph(tables.wa_weapon(Weapon::GRENADE)));
    CHECK(aim_glyph(tables.bt_weapon(Weapon::BLACK_HOLE_GRENADE)) == aim_glyph(tables.wa_weapon(Weapon::GRENADE)));
    CHECK(aim_glyph(tables.bt_weapon(Weapon::SENTRY_GUN)) == aim_glyph(tables.wa_weapon(Weapon::DYNAMITE)));
    CHECK(aim_glyph(tables.bt_weapon(Weapon::BUFFALO_OF_LIES)) == aim_glyph(tables.wa_weapon(Weapon::MAD_COW)));
    CHECK(aim_glyph(tables.bt_weapon(Weapon::BOOMERANG)) != 0);
    CHECK(aim_glyph(tables.bt_weapon(Weapon::SENTRY_GUN)) != 0);
}

TEST_CASE("a kind's weight in crates is its Crates bar times 20 as a byte, and a crate holds one",
          "[setup][bt weapons]") {
    const Tables tables;
    std::array<BtWeaponRow, BT_WEAPON_COUNT> rows{};
    rows[wh::ids::bt_weapon_index(Weapon::BOOMERANG)].crates = 2;
    rows[wh::ids::bt_weapon_index(Weapon::SENTRY_GUN)].crates = 5;
    // Past the bar's range the byte wraps, as WA's does.
    rows[wh::ids::bt_weapon_index(Weapon::CLONED_SHEEP)].crates = 13;
    const auto bt = std::make_unique<std::array<WeaponDef, BT_KIND_COUNT>>();
    fill_bt_defaults(*bt, *tables.wa, rows);
    CHECK((*bt)[wh::ids::bt_weapon_index(Weapon::BOOMERANG)].drop_weight == 40);
    CHECK((*bt)[wh::ids::bt_weapon_index(Weapon::SENTRY_GUN)].drop_weight == 100);
    CHECK((*bt)[wh::ids::bt_weapon_index(Weapon::CLONED_SHEEP)].drop_weight == 4);
    CHECK((*bt)[wh::ids::bt_weapon_index(Weapon::STICKY_GRENADE)].drop_weight == 0);
    for (const WeaponDef& weapon : std::span(*bt).first(BT_WEAPON_COUNT)) {
        CHECK(weapon.crate_payload == 1);
    }
}
