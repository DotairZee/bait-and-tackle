// SPDX-License-Identifier: GPL-3.0-or-later
// Worms 2's versions of WA's weapons (setup/bt_versions.hh). WA's scheme
// already gives most of its weapons Worms 2's numbers; these are the ones it
// gives others. Worms 2's come from its weapon files, which name an
// explosion's size, push and drop as WA's parameters do.
#include <setup/bt_versions.hh>

#include <weapons/weapon_settings.hh>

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

// A number in both games, each at the scheme's full power.
struct Pair {
    std::int32_t wa = 0;
    std::int32_t worms2 = 0;
};

// `now`, WA's at the scheme's power, as Worms 2's at that power.
std::int32_t in_worms2(std::int32_t now, const Pair& pair) { return now * pair.worms2 / pair.wa; }

void set_blast(ShotConfig& shot, std::int32_t push_percent, std::int32_t drop_percent) {
    shot.explosion_push_percent = push_percent;
    shot.explosion_drop_percent = drop_percent;
}

// Stronger than WA's, with a push, its fragments slower and spread wider.
void mortar(WeaponDef& weapon) {
    constexpr Pair BLAST{.wa = 15, .worms2 = 20};
    change_weapon_settings<LaunchSettings>(weapon, [&BLAST](LaunchSettings& settings) {
        ShotSet& shots = settings.shots;
        shots.first_shot.explosion_size = in_worms2(shots.first_shot.explosion_size, BLAST);
        set_blast(shots.first_shot, 25, 25);
        shots.second_shot.explosion_size = in_worms2(shots.second_shot.explosion_size, BLAST);
        shots.fragments[fragment::SPEED_PERCENT] =
            in_worms2(shots.fragments[fragment::SPEED_PERCENT], {.wa = 20, .worms2 = 10});
        shots.fragments[fragment::TURN_DEGREES] =
            in_worms2(shots.fragments[fragment::TURN_DEGREES], {.wa = 40, .worms2 = 45});
    });
}

// It throws a worm it digs into up twice as steeply.
void blow_torch(WeaponDef& weapon) {
    change_weapon_settings<ToolSettings>(weapon, [](ToolSettings& settings) {
        settings.degrees = in_worms2(settings.degrees, {.wa = 15, .worms2 = 30});
    });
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
            in_worms2(settings.shots.second_shot.explosion_size, {.wa = 75, .worms2 = 50});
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

struct Version {
    Weapon weapon;
    void (*apply)(WeaponDef&);
};

constexpr std::array<Version, VERSIONED_WEAPONS.size()> WORMS2{{
    {.weapon = Weapon::MORTAR, .apply = mortar},
    {.weapon = Weapon::BLOW_TORCH, .apply = blow_torch},
    {.weapon = Weapon::POSTAL_STRIKE, .apply = postal_strike},
    {.weapon = Weapon::SUPER_BANANA, .apply = super_banana},
    {.weapon = Weapon::MING_VASE, .apply = ming_vase},
    {.weapon = Weapon::SHEEP_STRIKE, .apply = sheep_strike},
    {.weapon = Weapon::NUCLEAR_BOMB, .apply = nuclear_bomb},
}};

consteval bool in_versioned_order() {
    for (std::size_t index = 0; index < WORMS2.size(); ++index) {
        if (WORMS2.at(index).weapon != VERSIONED_WEAPONS.at(index)) {
            return false;
        }
    }

    return true;
}

static_assert(in_versioned_order());

}  // namespace

void apply_versions(std::array<WeaponDef, WEAPON_COUNT>& weapons, const BtVersions& versions) {
    for (std::size_t index = 0; index < versions.size(); ++index) {
        if (versions[index] == WeaponVersion::WORMS2) {
            const Version& version = WORMS2[index];
            version.apply(weapons[ids::weapon_index(version.weapon)]);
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
