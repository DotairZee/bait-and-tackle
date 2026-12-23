// SPDX-License-Identifier: GPL-3.0-or-later
// The figures are Worms W.M.D's, brought to WA's scale: what a full burst or
// the best hit does to a worm is about what it does there.
#include <setup/mounted_weapon_defaults.hh>

#include <weapons/weapon_settings.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim::setup::weapon_defaults {

namespace {

constexpr std::int32_t SHELL_BLAST = 32;
constexpr std::int32_t SHELL_PUSH_PERCENT = 70;
constexpr std::int32_t BOMB_BLAST = 28;
constexpr std::int32_t BOMB_FRAGMENTS = 4;
constexpr std::int32_t FRAGMENT_BLAST = 24;

constexpr std::int32_t BULLET_DAMAGE = 3;
constexpr std::int32_t BULLET_PUSH_PERCENT = 40;
constexpr std::int32_t HELICOPTER_BULLET_DAMAGE = 2;
// The Sniper Rifle's damage is drawn as it fires (objects/vehicle.cc).
constexpr std::int32_t SNIPER_DAMAGE = 40;
constexpr std::int32_t SNIPER_PUSH_PERCENT = 400;
constexpr std::int32_t SNIPER_RANGE = 4000;

constexpr std::int32_t FLAME_LIFETIME_MS = 2000;

constexpr std::int32_t BEAT_DAMAGE = 6;
constexpr std::int32_t BEAT_PUSH_PERCENT = 60;
// Farther than any map is wide.
constexpr std::int32_t BEAT_RANGE = 8000;

void bullets(WeaponDef& weapon, std::int32_t damage, std::int32_t push_percent) {
    change_weapon_settings<GunSettings>(weapon, [damage, push_percent](GunSettings& gun) {
        gun.burst = 1;
        gun.wobble_degrees = 0;
        gun.pellets = 1;
        gun.spread = 0;
        gun.damage = damage;
        gun.damage_spread = 0;
        gun.push_percent = push_percent;
    });
}

void tank_shell(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& shell = launch.shots.first_shot;
        shell.sprite = std::to_underlying(ids::BtSprite::TANK_SHELL);
        shell.explosion_size = SHELL_BLAST;
        shell.explosion_push_percent = SHELL_PUSH_PERCENT;
        // It is heavy: no wind moves it.
        shell.wind_percent = 0;
    });
}

void mortar_bomb(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        launch.shots.first_shot.sprite = std::to_underlying(ids::BtSprite::MORTAR_BOMB);
        launch.shots.first_shot.explosion_size = BOMB_BLAST;
        launch.shots.fragments[fragment::COUNT] = BOMB_FRAGMENTS;
        launch.shots.second_shot.explosion_size = FRAGMENT_BLAST;
    });
}

}  // namespace

void fill_mounted_defaults(std::array<WeaponDef, BT_KIND_COUNT>& weapons,
                           const std::array<WeaponDef, WEAPON_COUNT>& wa) {
    const auto fill = [&weapons, &wa](VehicleKind kind, Weapon from) -> WeaponDef& {
        WeaponDef& weapon = weapons[ids::bt_weapon_index(weapon_of(kind))];
        weapon = wa[ids::weapon_index(from)];
        weapon.drop_weight = 0;
        weapon.crate_payload = 1;
        return weapon;
    };

    tank_shell(fill(VehicleKind::TANK, Weapon::BAZOOKA));
    bullets(fill(VehicleKind::HELICOPTER, Weapon::MINIGUN), HELICOPTER_BULLET_DAMAGE, BULLET_PUSH_PERCENT);
    bullets(fill(VehicleKind::MACHINE_GUN, Weapon::MINIGUN), BULLET_DAMAGE, BULLET_PUSH_PERCENT);
    WeaponDef& sniper = fill(VehicleKind::SNIPER_RIFLE, Weapon::MINIGUN);
    bullets(sniper, SNIPER_DAMAGE, SNIPER_PUSH_PERCENT);
    change_weapon_settings<GunSettings>(sniper, [](GunSettings& gun) { gun.range = SNIPER_RANGE; });
    mortar_bomb(fill(VehicleKind::MORTAR, Weapon::MORTAR));
    change_weapon_settings<FlameSettings>(fill(VehicleKind::FLAMETHROWER, Weapon::FLAME_THROWER),
                                          [](FlameSettings& flame) { flame.lifetime_ms = FLAME_LIFETIME_MS; });

    WeaponDef& dubstep = fill(VehicleKind::DUBSTEP_GUN, Weapon::MINIGUN);
    bullets(dubstep, BEAT_DAMAGE, BEAT_PUSH_PERCENT);
    change_weapon_settings<GunSettings>(dubstep, [](GunSettings& gun) { gun.range = BEAT_RANGE; });

    // These hit by themselves (objects/vehicle.cc): only their kind is needed.
    for (const VehicleKind kind : {VehicleKind::MECH, VehicleKind::DRILL_BOAT, VehicleKind::ROCKET_CAR}) {
        fill(kind, Weapon::BASEBALL_BAT);
    }
}

}  // namespace wh::sim::setup::weapon_defaults
