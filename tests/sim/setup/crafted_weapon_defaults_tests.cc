// SPDX-License-Identifier: GPL-3.0-or-later
// The crafted kinds' built-in definitions
// (setup/crafted_weapon_defaults.hh): each its base weapon with one thing
// changed, built only in a match with crafting on.
#include <setup/bt_weapon_defaults.hh>
#include <setup/crafted_weapon_defaults.hh>
#include <setup/weapon_defaults.hh>
#include <weapons/traits.hh>
#include <weapons/walking_shot.hh>
#include <weapons/weapon_settings.hh>
#include <worms/worm_weapons.hh>

#include <wh/sim/setup/weapon_table.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/settings_block.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

using namespace wh::sim;
using namespace wh::sim::setup::weapon_defaults;
using wh::sim::setup::build_weapon_table;

namespace {

struct Tables {
    std::unique_ptr<std::array<WeaponDef, WEAPON_COUNT>> wa = std::make_unique<std::array<WeaponDef, WEAPON_COUNT>>();
    std::unique_ptr<std::array<WeaponDef, BT_KIND_COUNT>> bt = std::make_unique<std::array<WeaponDef, BT_KIND_COUNT>>();

    Tables() {
        fill_defaults(*wa, {});
        fill_crafted_defaults(*bt, *wa);
    }

    [[nodiscard]] const WeaponDef& crafted(Weapon kind) const { return (*bt)[wh::ids::bt_weapon_index(kind)]; }

    [[nodiscard]] const WeaponDef& base(Weapon kind) const {
        return (*wa)[wh::ids::weapon_index(wh::ids::crafted_from(kind))];
    }
};

template <typename T>
T settings(const WeaponDef& weapon) {
    return weapon_settings<T>(weapon);
}

ShotSet shots(const WeaponDef& weapon) { return settings<LaunchSettings>(weapon).shots; }

std::int32_t fragments(const WeaponDef& weapon) { return shots(weapon).fragments[fragment::KIND]; }

}  // namespace

TEST_CASE("every crafted kind is held and used as the weapon it is made after, and none is in a crate",
          "[setup][crafting]") {
    const Tables tables;
    for (std::size_t index = 0; index < wh::ids::CRAFTED_WEAPON_COUNT; ++index) {
        const Weapon kind = weapon_kind(WEAPON_COUNT + BT_WEAPON_COUNT + index);
        CAPTURE(std::to_underlying(kind));
        REQUIRE(wh::ids::crafted_weapon(kind));
        const WeaponDef& weapon = tables.crafted(kind);
        const WeaponDef& base = tables.base(kind);
        CHECK(weapon != base);
        CHECK(weapon.aim_style == base.aim_style);
        CHECK(weapon.type == base.type);
        CHECK(weapon.hotkey_group == base.hotkey_group);
        CHECK(aim_glyph(weapon) == aim_glyph(base));
        CHECK(weapon.drop_weight == 0);
        CHECK(weapon.crate_payload == 1);
        CHECK(weapon_traits(weapon).uses_cursor == weapon_traits(base).uses_cursor);
        CHECK(weapon_traits(weapon).shows_fuse == weapon_traits(base).shows_fuse);
    }

    // The kinds a scheme stocks are left as they were.
    CHECK(tables.crafted(Weapon::BOOMERANG) == WeaponDef{});
}

TEST_CASE("the crafted guns and blows hit harder or more often than their bases", "[setup][crafting]") {
    const Tables tables;
    CHECK(tables.crafted(Weapon::TRIPLE_BARREL_SHOTGUN).shot_limit == 3);
    CHECK(settings<GunSettings>(tables.crafted(Weapon::TRIPLE_BARREL_SHOTGUN)).damage == 20);
    CHECK(tables.crafted(Weapon::LASER_SHOTGUN).shot_limit == 2);
    CHECK(settings<GunSettings>(tables.crafted(Weapon::LASER_SHOTGUN)).damage == 25);
    CHECK(settings<GunSettings>(tables.crafted(Weapon::LASER_SHOTGUN)).push_percent == 120);
    CHECK(settings<FirePunchSettings>(tables.crafted(Weapon::MEGA_PUNCH)).damage == 35);
    CHECK(settings<FirePunchSettings>(tables.crafted(Weapon::MEGA_PUNCH)).strength >
          settings<FirePunchSettings>(tables.base(Weapon::MEGA_PUNCH)).strength);
    CHECK(tables.crafted(Weapon::ALLOY_BAT).options == 40);
    CHECK(tables.crafted(Weapon::ALLOY_BAT).parameter == 140);
    CHECK(tables.crafted(Weapon::DOUBLE_PROD).shot_limit == 2);
    CHECK(settings<ProdSettings>(tables.crafted(Weapon::FURIOUS_PROD)).damage == 1);
    CHECK(settings<ProdSettings>(tables.crafted(Weapon::FURIOUS_PROD)).strength == 7);
}

TEST_CASE("the crafted shots leave fire, gas, mines or more clusters", "[setup][crafting]") {
    const Tables tables;
    CHECK(fragments(tables.crafted(Weapon::BAZOOKA_PIE)) == std::to_underlying(Fragments::FIRE));
    CHECK(shots(tables.crafted(Weapon::BAZOOKA_PIE)).fragments[fire_fragment::FLAMES] == 16);
    CHECK(fragments(tables.crafted(Weapon::BARBECUED_SHEEP)) == std::to_underlying(Fragments::FIRE));
    CHECK(stuck_jump(shots(tables.crafted(Weapon::BARBECUED_SHEEP)).first_shot).power == 79);
    CHECK(stuck_jump(shots(tables.crafted(Weapon::BARBECUED_SHEEP)).first_shot).degrees == 25);
    CHECK(fragments(tables.crafted(Weapon::POISONED_DYNAMITE)) == std::to_underlying(Fragments::GAS));
    CHECK(shots(tables.crafted(Weapon::POISONED_DYNAMITE)).fragments[gas_fragment::CLOUDS] == 22);
    CHECK(shots(tables.crafted(Weapon::POISONED_DYNAMITE)).fragments[gas_fragment::AMOUNT] == 5);
    CHECK(fragments(tables.crafted(Weapon::HOLY_MINE_GRENADE)) == std::to_underlying(Fragments::MINES));
    CHECK(shots(tables.crafted(Weapon::HOLY_MINE_GRENADE)).fragments[fragment::COUNT] == 3);

    const ShotSet mk2 = shots(tables.crafted(Weapon::CLUSTER_BOMB_MK2));
    CHECK(mk2.fragments[fragment::KIND] == std::to_underlying(Fragments::SECOND_SHOTS));
    CHECK(mk2.fragments[fragment::COUNT] == 10);
    const ShotSet clustile = shots(tables.crafted(Weapon::HOMING_CLUSTILE));
    CHECK(clustile.first_shot.flight == Flight::HOMING);
    CHECK(clustile.fragments[fragment::COUNT] == 4);
    CHECK(clustile.fragments[fragment::DEGREES] < 0);
    CHECK(clustile.second_shot.sprite == mk2.second_shot.sprite);

    // The Delayed Clusters' lie where they roll until their fuse is out.
    const ShotSet delayed = shots(tables.crafted(Weapon::DELAYED_CLUSTERS));
    CHECK(delayed.fragments[fragment::COUNT] == 8);
    CHECK(delayed.second_shot.hits == 0);
    CHECK(delayed.second_shot.fuse_ms == 2000);
    CHECK(delayed.second_shot.bounce_percent == 40);
}

TEST_CASE("the crafted walkers, strikes and tools", "[setup][crafting]") {
    const Tables tables;
    const ShotConfig sheep = shots(tables.crafted(Weapon::SUPER_FLATULENCE_SHEEP)).first_shot;
    CHECK(sheep.gas_delay_ms == 1000);
    CHECK(sheep.gas_strength == 2);
    CHECK(sheep.explosion_size == 70);
    CHECK(walk_speed_percent(shots(tables.crafted(Weapon::AGILE_OLD_LADY)).first_shot) == 61);

    const ShotSet demon = drop_shots(strike_settings(tables.crafted(Weapon::DEMON_STRIKE)));
    CHECK(demon.fragments[fragment::KIND] == std::to_underlying(Fragments::FIRE));
    CHECK(demon.first_shot.explosion_size == 30);
    const ShotSet carpet = drop_shots(strike_settings(tables.crafted(Weapon::STINKING_CARPET_BOMB)));
    CHECK(carpet.fragments[fragment::KIND] == std::to_underlying(Fragments::GAS));
    CHECK(carpet.fragments[gas_fragment::CLOUDS] == 2);
    CHECK(carpet.first_shot.bounces_left == 5);
    const ShotSet rain = settings<ArmageddonSettings>(tables.crafted(Weapon::WORMAGEDDON)).rain;
    CHECK(rain.fragments[fragment::KIND] == std::to_underlying(Fragments::FIRE_AND_GAS));
    CHECK(rain.fragments[fire_fragment::CLOUDS] == 4);

    CHECK(settings<ToolSettings>(tables.crafted(Weapon::FULL_BLOW_TORCH)).tool_ms == 6500);
    CHECK(settings<ToolSettings>(tables.crafted(Weapon::FULL_BLOW_TORCH)).damage == 20);
    CHECK(tables.crafted(Weapon::SAFE_TELEPORT).retreat_time == 10000);
}

TEST_CASE("the weapon table has the crafted kinds only with crafting on, and one shot of each under a one-shot scheme",
          "[setup][crafting]") {
    for (const bool crafting : {false, true}) {
        for (const bool one_shot : {false, true}) {
            CAPTURE(crafting, one_shot);
            const auto match = std::make_unique<MatchState>();
            match->setup.bt.on = true;
            match->setup.bt.crafting.on = crafting;
            const auto block = std::make_unique<SettingsBlock>();
            block->logic_version = 500;
            block->shots_keep_turn = one_shot ? 1 : 0;
            block->round_ends_with_turn = one_shot ? 1 : 0;
            REQUIRE(build_weapon_table(*block, *match).has_value());
            const std::int32_t limit = weapon_def(match->setup, Weapon::TRIPLE_BARREL_SHOTGUN).shot_limit;
            CHECK(limit == (!crafting ? 0 : one_shot ? 1 : 3));
        }
    }
}
