// SPDX-License-Identifier: GPL-3.0-or-later
// Worms 2's and Worms W.M.D's versions of weapons (setup/bt_versions.hh). WA's
// scheme already gives most of its weapons Worms 2's numbers; these are the ones it
// gives others. Worms 2's come from its weapon files, which name an
// explosion's size, push and drop as WA's parameters do.
#include <setup/bt_versions.hh>

#include <setup/crafted_weapon_defaults.hh>
#include <weapons/weapon_settings.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/projectile.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim::setup::weapon_defaults {

namespace {

// A number in WA and in the other game, each at the scheme's full power.
struct Pair {
    std::int32_t wa = 0;
    std::int32_t other = 0;
};

// `now`, WA's at the scheme's power, as the other game's at that power.
std::int32_t in_other(std::int32_t now, const Pair& pair) { return now * pair.other / pair.wa; }

void set_blast(ShotConfig& shot, std::int32_t push_percent, std::int32_t drop_percent) {
    shot.explosion_push_percent = push_percent;
    shot.explosion_drop_percent = drop_percent;
}

// Stronger than WA's, with a push, its fragments slower and spread wider.
void mortar(WeaponDef& weapon) {
    constexpr Pair BLAST{.wa = 15, .other = 20};
    change_weapon_settings<LaunchSettings>(weapon, [&BLAST](LaunchSettings& settings) {
        ShotSet& shots = settings.shots;
        shots.first_shot.explosion_size = in_other(shots.first_shot.explosion_size, BLAST);
        set_blast(shots.first_shot, 25, 25);
        shots.second_shot.explosion_size = in_other(shots.second_shot.explosion_size, BLAST);
        shots.fragments[fragment::SPEED_PERCENT] =
            in_other(shots.fragments[fragment::SPEED_PERCENT], {.wa = 20, .other = 10});
        shots.fragments[fragment::TURN_DEGREES] =
            in_other(shots.fragments[fragment::TURN_DEGREES], {.wa = 40, .other = 45});
    });
}

// It throws a worm it digs into up twice as steeply.
void blow_torch(WeaponDef& weapon) {
    change_weapon_settings<ToolSettings>(
        weapon, [](ToolSettings& settings) { settings.degrees = in_other(settings.degrees, {.wa = 15, .other = 30}); });
}

// Pushes half as hard again.
void super_banana(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(
        weapon, [](LaunchSettings& settings) { set_blast(settings.shots.first_shot, 150, 75); });
}

// Its pieces do 50 damage, not 75.
void ming_vase(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& settings) {
        settings.shots.second_shot.explosion_size =
            in_other(settings.shots.second_shot.explosion_size, {.wa = 75, .other = 50});
    });
}

void postal_strike(WeaponDef& weapon) {
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        set_blast(shots.first_shot, 100, 10);
        set_drop_shots(strike, shots);
    });
}

// Five sheep, not on fire.
void sheep_strike(WeaponDef& weapon) {
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        shots.first_shot.sprite = std::to_underlying(ids::Sprite::SHEEPFAL);
        shots.first_shot.trail_kind = 0;
        set_drop_shots(strike, shots);
    });
}

// The water rises, and no worm is poisoned.
void nuclear_bomb(WeaponDef& weapon) {
    change_weapon_settings<NuclearTestSettings>(weapon, [](NuclearTestSettings& settings) { settings.poison = 0; });
}

// It fires bolts that bounce off the land, go exactly where they are aimed and
// push nothing, one each quarter of a second. They hurt as much.
void luzi(WeaponDef& weapon) {
    constexpr std::int32_t BOLT_GAP_MS = 250;
    change_weapon_settings<GunSettings>(weapon, [](GunSettings& gun) {
        gun.layers |= BULLETS_BOUNCE;
        gun.burst_delay_ms = BOLT_GAP_MS;
        gun.push_percent = 0;
        gun.damage_spread = 0;
        gun.wobble_degrees = 0;
        gun.spread = 0;
    });
}

// Weaker than the Homing Missile, and it bursts into four bomblets.
void homing_clustile(WeaponDef& weapon) {
    constexpr Pair BLAST{.wa = 50, .other = 40};
    constexpr Pair BOMBLET{.wa = 50, .other = 10};
    change_weapon_settings<LaunchSettings>(weapon, [&BLAST, &BOMBLET](LaunchSettings& settings) {
        ShotSet& shots = settings.shots;
        shots.second_shot = shots.first_shot;
        shots.second_shot.hits = 0x2183EU;
        shots.second_shot.explosion_size = in_other(shots.first_shot.explosion_size, BOMBLET);
        shots.second_shot.cycle_length = 1;
        shots.second_shot.sprite = std::to_underlying(ids::Sprite::CLUSTLET);
        shots.second_shot.spin_mode = 2;
        shots.second_shot.flight = Flight::BALLISTIC;
        shots.second_shot.bounce_percent = 1;
        shots.second_shot.bounce_directions = 0x8U;
        shots.first_shot.explosion_size = in_other(shots.first_shot.explosion_size, BLAST);
        shots.fragments[fragment::KIND] = std::to_underlying(Fragments::SECOND_SHOTS);
        shots.fragments[fragment::COUNT] = 4;
        shots.fragments[fragment::DEGREES] = -1;
        shots.fragments[fragment::TURN_DEGREES] = 50;
        shots.fragments[fragment::SPEED_PERCENT] = 45;
        shots.fragments[fragment::SPEED_SPREAD_PERCENT] = 45;
    });
}

// Weaker than the Sheep, and its blast shocks the worms near it.
void electric_sheep(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& settings) {
        ShotConfig& sheep = settings.shots.first_shot;
        sheep.sprite = std::to_underlying(ids::BtSprite::ELECTRIC_SHEEP);
        sheep.explosion_size = in_other(sheep.explosion_size, {.wa = 75, .other = 60});
        settings.shots.fragments[fragment::KIND] = std::to_underlying(Fragments::SHOCKS);
    });
}

// Weaker than the Dynamite, and its blast lets out poison gas.
void poisoned_dynamite(WeaponDef& weapon) {
    constexpr std::int32_t CLOUDS = 22;
    constexpr std::int32_t POISON = 5;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& settings) {
        ShotSet& shots = settings.shots;
        shots.first_shot.explosion_size = in_other(shots.first_shot.explosion_size, {.wa = 75, .other = 65});
        shots.fragments[fragment::KIND] = std::to_underlying(Fragments::GAS);
        shots.fragments[gas_fragment::CLOUDS] = CLOUDS;
        shots.fragments[gas_fragment::AMOUNT] = POISON;
    });
}

// Three of them side by side, each a little stronger.
void triple_bunker_buster(WeaponDef& weapon) {
    constexpr std::int32_t BUSTERS = 3;
    constexpr std::int32_t APART = 30;
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        strike.drops = BUSTERS;
        strike.spacing = APART;
        ShotSet shots = drop_shots(strike);
        shots.first_shot.explosion_size = in_other(shots.first_shot.explosion_size, {.wa = 30, .other = 35});
        set_drop_shots(strike, shots);
    });
}

struct Version {
    Weapon weapon;
    void (*apply)(WeaponDef&);
};

constexpr std::array<Version, VERSIONED_WEAPONS.size()> OTHERS{{
    {.weapon = Weapon::MORTAR, .apply = mortar},
    {.weapon = Weapon::BLOW_TORCH, .apply = blow_torch},
    {.weapon = Weapon::POSTAL_STRIKE, .apply = postal_strike},
    {.weapon = Weapon::SUPER_BANANA, .apply = super_banana},
    {.weapon = Weapon::MING_VASE, .apply = ming_vase},
    {.weapon = Weapon::SHEEP_STRIKE, .apply = sheep_strike},
    {.weapon = Weapon::NUCLEAR_BOMB, .apply = nuclear_bomb},
    {.weapon = Weapon::UZI, .apply = luzi},
    {.weapon = Weapon::HOLY_GRENADE, .apply = holy_mine_grenade},
    {.weapon = Weapon::HOMING_MISSILE, .apply = homing_clustile},
    {.weapon = Weapon::SHEEP, .apply = electric_sheep},
    {.weapon = Weapon::DYNAMITE, .apply = poisoned_dynamite},
    {.weapon = Weapon::BUNKER_BUSTER, .apply = triple_bunker_buster},
}};

consteval bool in_versioned_order() {
    for (std::size_t index = 0; index < OTHERS.size(); ++index) {
        if (OTHERS.at(index).weapon != VERSIONED_WEAPONS.at(index).weapon) {
            return false;
        }
    }

    return true;
}

static_assert(in_versioned_order());

}  // namespace

void apply_versions(MatchSetup& setup) {
    for (const Version& version : OTHERS) {
        if (plays_other_version(setup.bt.versions, version.weapon)) {
            version.apply(weapon_def(setup, version.weapon));
        }
    }
}

void apply_counts(std::array<WeaponDef, WEAPON_COUNT>& weapons, const BtCounts& counts) {
    for (std::size_t index = 0; index < counts.size(); ++index) {
        const std::int32_t count = counts[index];
        if (count == 0) {
            continue;
        }

        const ids::Weapon kind = COUNTED_WEAPONS[index];
        WeaponDef& weapon = weapons[ids::weapon_index(kind)];
        if (kind == ids::Weapon::HANDGUN || kind == ids::Weapon::MINIGUN) {
            change_weapon_settings<GunSettings>(weapon, [count](GunSettings& settings) { settings.burst = count; });
        } else {
            weapon.shot_limit = count;
        }
    }
}

}  // namespace wh::sim::setup::weapon_defaults
