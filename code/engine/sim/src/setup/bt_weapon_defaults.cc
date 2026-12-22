// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's kinds' built-in definitions. Worms 2's three weapons that
// WA never had are its Cluster Bomb, Air Strike and Mad Cows with one thing
// changed each, so each starts from WA's definition of that weapon and keeps
// its sounds and looks, as Worms 2's do. The later games' weapons start from
// the WA weapon nearest them.
#include <setup/bt_weapon_defaults.hh>

#include <weapons/homing_shot.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/walking_shot.hh>
#include <weapons/weapon_settings.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/shot_looks.hh>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim::setup::weapon_defaults {

namespace {

// Worms 2's weapon files give each homing shot a wait before it turns
// toward its target and a time it keeps turning: 200 and 500 ms for the
// Homing Cluster's bomblets, 50 and 4750 ms for the Homing Air-Strike's
// missiles.
constexpr HomingSettings BOMBLET_HOMING{.homing = Homing::STRAIGHT, .delay_ms = 200, .left_ms = 500};
constexpr HomingSettings STRIKE_HOMING{.homing = Homing::STRAIGHT, .delay_ms = 50, .left_ms = 4750};

// The rest of the Homing Cluster's numbers there: a stronger blast than the
// Cluster Bomb's, and weaker bomblets thrown closer together.
constexpr std::int32_t HOMING_CLUSTER_BLAST = 50;
constexpr std::int32_t BOMBLET_BLAST = 25;
constexpr std::int32_t BOMBLET_COUNT = 5;
constexpr std::int32_t BOMBLET_SPEED_PERCENT = 50;
constexpr std::int32_t BOMBLET_TURN_DEGREES = 15;
// And the Homing Air-Strike's.
constexpr std::int32_t STRIKE_BLAST = 30;
constexpr std::int32_t STRIKE_DROP_PERCENT = 15;
constexpr std::int32_t FULL_PUSH_PERCENT = 100;

// A homing shot keeps its look, and leaves this smoke once it turns.
constexpr std::int32_t HOMING_TRAIL_RATE = 20;
constexpr std::int32_t HOMING_TRAIL_SCALE = 100;
constexpr std::int32_t HOMING_BUBBLE_RATE = 50;

// A homing shot's fuse, as WA's Homing Missile's.
constexpr std::int32_t HOMING_FUSE_MS = 10000;

// The Buffalo of Lies charges six times, each blast doing up to 32 damage.
constexpr std::int32_t BUFFALO_CHARGES = 6;
constexpr std::int32_t BUFFALO_BLAST = 32;
// A walking shot that cannot jump where it is stuck blows up there instead.
constexpr std::int32_t EXPLODES_WHERE_STUCK = -1;
// With WA's other animals, on F11.
constexpr std::int32_t BUFFALO_HOTKEY_GROUP = 11;

// The Sticky Grenade's blast: Worms W.M.D's, up to 45 damage.
constexpr std::int32_t STICKY_BLAST = 45;
// The Boomerang flies for up to ten seconds, as WA's Homing Missile may, and
// bounces off worms as low as a grenade thrown on the low bounce.
constexpr std::int32_t BOOMERANG_FLIGHT_MS = 10000;
constexpr std::int32_t BOOMERANG_BOUNCE_PERCENT = 30;
// The Black Hole Grenade's container is heavy, falling half as fast again as
// the Grenade, and opens where it rests, or where it is after ten seconds.
constexpr std::int32_t BLACK_HOLE_GRAVITY_PERCENT = 150;
constexpr std::int32_t BLACK_HOLE_OPENS_MS = 10000;
// The Sentry Gun stands guard where it comes to rest, or where it is after
// ten seconds; destroyed, it blows up with Worms 3's blast of 20.
constexpr std::int32_t SENTRY_STANDS_MS = 10000;
constexpr std::int32_t SENTRY_BLAST = 20;

// A weapon's Crates byte times 20, kept as a byte, is its weight among a
// crate's weapons.
constexpr std::int32_t CRATE_WEIGHT_PER_STEP = 20;
constexpr std::int32_t CRATE_WEIGHT_MASK = 0xFF;

const WeaponDef& wa_weapon(const std::array<WeaponDef, WEAPON_COUNT>& wa, Weapon kind) {
    return wa[ids::weapon_index(kind)];
}

// A shot that flies as it did and then turns toward the worm's target.
void make_homing(ShotConfig& shot, const HomingSettings& homing) {
    shot.flight = Flight::HOMING;
    shot.fuse_ms = HOMING_FUSE_MS;
    set_homing_look(shot, {.sprite = shot.sprite, .spin = shot.spin_mode});
    set_second_trail(shot, {.kind = shot.trail_kind,
                            .rate = HOMING_TRAIL_RATE,
                            .scale = HOMING_TRAIL_SCALE,
                            .bubble_rate = HOMING_BUBBLE_RATE});
    set_homing(shot, homing);
}

// A blast of up to `size` damage, set off `drop_percent` of it lower.
void set_blast(ShotConfig& shot, std::int32_t size, std::int32_t drop_percent) {
    shot.explosion_size = size;
    shot.explosion_push_percent = FULL_PUSH_PERCENT;
    shot.explosion_drop_percent = drop_percent;
}

// The Homing Cluster: the Cluster Bomb, thrown after its worm marks a target,
// whose blast does up to 50 damage and whose five bomblets turn toward the
// target as they fly, each doing up to 25.
WeaponDef homing_cluster_bomb(const WeaponDef& cluster_bomb) {
    WeaponDef weapon = cluster_bomb;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotSet& shots = launch.shots;
        set_blast(shots.first_shot, HOMING_CLUSTER_BLAST, 0);
        set_blast(shots.second_shot, BOMBLET_BLAST, 0);
        make_homing(shots.second_shot, BOMBLET_HOMING);
        shots.fragments[fragment::COUNT] = BOMBLET_COUNT;
        shots.fragments[fragment::SPEED_PERCENT] = BOMBLET_SPEED_PERCENT;
        shots.fragments[fragment::TURN_DEGREES] = BOMBLET_TURN_DEGREES;
    });
    return weapon;
}

// The Homing Air-Strike: the Air Strike's five missiles, each turning toward
// the marked target as it falls, each doing up to 30 damage.
WeaponDef homing_air_strike(const WeaponDef& air_strike) {
    WeaponDef weapon = air_strike;
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        set_blast(shots.first_shot, STRIKE_BLAST, STRIKE_DROP_PERCENT);
        make_homing(shots.first_shot, STRIKE_HOMING);
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Cloned Sheep: a herd of up to five sheep let go at once, as the Mad
// Cows are, each one the Sheep itself: it walks, jumps where it is stuck,
// bleats and blows up when its worm sets it off, for up to 75 damage.
WeaponDef cloned_sheep(const WeaponDef& mad_cow, const WeaponDef& sheep) {
    WeaponDef weapon = mad_cow;
    const ShotConfig one_sheep = weapon_settings<LaunchSettings>(sheep).shots.first_shot;
    change_weapon_settings<LaunchSettings>(
        weapon, [&one_sheep](LaunchSettings& launch) { launch.shots.first_shot = one_sheep; });
    return weapon;
}

// The Buffalo of Lies (Worms: Open Warfare 2): let go like the Sheep, it
// charges along the ground without jumping, blows up whenever it runs into
// land or a worm and charges on through the hole, six times in all. It cannot
// be set off by hand.
WeaponDef buffalo_of_lies(const WeaponDef& sheep) {
    WeaponDef weapon = sheep;
    weapon.hotkey_group = BUFFALO_HOTKEY_GROUP;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& buffalo = launch.shots.first_shot;
        buffalo.explosion_size = BUFFALO_BLAST;
        buffalo.sprite = std::to_underlying(ids::BtSprite::BUFFALO);
        buffalo.detonation = Detonation::NONE;
        buffalo.bounces_left = BUFFALO_CHARGES;
        set_stuck_jump(buffalo, {.degrees = EXPLODES_WHERE_STUCK});
    });
    return weapon;
}

// The Sticky Grenade (Worms 3D, Worms W.M.D): thrown as the Grenade is, with
// its fuse, it sticks where it first touches land and goes off when the
// fuse runs out.
WeaponDef sticky_grenade(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& sticky = launch.shots.first_shot;
        sticky.flight = Flight::STICKY;
        sticky.sprite = std::to_underlying(ids::BtSprite::STICKY);
        sticky.explosion_size = STICKY_BLAST;
    });
    return weapon;
}

// The Boomerang (Worms 2: Armageddon, Worms: Open Warfare 2, Worms 3): thrown
// as the Grenade is, it does no harm. A worm it hits takes a push, and the
// land it touches keeps it, as landscape worms can walk across. Its worm's
// fire key turns it back, and caught it is back among the team's weapons.
// It picks up crates on the way.
WeaponDef boomerang(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& boomerang = launch.shots.first_shot;
        boomerang.flight = Flight::BOOMERANG;
        boomerang.sprite = std::to_underlying(ids::BtSprite::BOOMERANG);
        boomerang.detonation = Detonation::RETURNS;
        boomerang.explosion_size = 0;
        boomerang.fuse_ms = BOOMERANG_FLIGHT_MS;
        boomerang.fuse_shown_ms = 0;
        boomerang.bounce_percent = BOOMERANG_BOUNCE_PERCENT;
        boomerang.flight_sound = bt_looping_sound_id(ids::BtSound::BOOMERANG_WHIRL);
    });
    return weapon;
}

// The Black Hole Grenade (Worms 3, Worms 4): a heavy container, thrown as the
// Grenade is, opens a vortex where it comes to rest. For three turns the
// vortex pulls in the worms, mines and oil drums in its reach, which grows
// each turn, and swallows them (weapons/black_hole.hh).
WeaponDef black_hole_grenade(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& container = launch.shots.first_shot;
        container.flight = Flight::BLACK_HOLE;
        container.sprite = std::to_underlying(ids::BtSprite::BLACK_HOLE);
        container.detonation = Detonation::NONE;
        container.explosion_size = 0;
        container.gravity_percent = container.gravity_percent * BLACK_HOLE_GRAVITY_PERCENT / 100;
        container.fuse_ms = BLACK_HOLE_OPENS_MS;
        container.fuse_shown_ms = 0;
    });
    return weapon;
}

// The Sentry Gun (Worms 3, Worms 4 and later): set down in front of its worm
// as Dynamite is, it falls and stands guard where it rests
// (weapons/sentry_gun.hh).
WeaponDef sentry_gun(const WeaponDef& dynamite) {
    WeaponDef weapon = dynamite;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& gun = launch.shots.first_shot;
        gun.flight = Flight::SENTRY;
        gun.sprite = std::to_underlying(ids::BtSprite::SENTRY);
        gun.detonation = Detonation::NONE;
        gun.explosion_size = SENTRY_BLAST;
        gun.fuse_ms = SENTRY_STANDS_MS;
        gun.fuse_shown_ms = 0;
        gun.flight_sound = 0;
        gun.trail_kind = 0;
    });
    return weapon;
}

}  // namespace

void fill_bt_defaults(std::array<WeaponDef, BT_WEAPON_COUNT>& weapons, const std::array<WeaponDef, WEAPON_COUNT>& wa,
                      const std::array<BtWeaponRow, BT_WEAPON_COUNT>& rows) {
    weapons = {};
    weapons[ids::bt_weapon_index(Weapon::HOMING_CLUSTER_BOMB)] =
        homing_cluster_bomb(wa_weapon(wa, Weapon::CLUSTER_BOMB));
    weapons[ids::bt_weapon_index(Weapon::HOMING_AIR_STRIKE)] = homing_air_strike(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::CLONED_SHEEP)] =
        cloned_sheep(wa_weapon(wa, Weapon::MAD_COW), wa_weapon(wa, Weapon::SHEEP));
    weapons[ids::bt_weapon_index(Weapon::BOOMERANG)] = boomerang(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::STICKY_GRENADE)] = sticky_grenade(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::BUFFALO_OF_LIES)] = buffalo_of_lies(wa_weapon(wa, Weapon::SHEEP));
    weapons[ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE)] = black_hole_grenade(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::SENTRY_GUN)] = sentry_gun(wa_weapon(wa, Weapon::DYNAMITE));

    for (std::size_t kind = 0; kind < BT_WEAPON_COUNT; ++kind) {
        weapons[kind].drop_weight = math::wrapping_mul(rows[kind].crates, CRATE_WEIGHT_PER_STEP) & CRATE_WEIGHT_MASK;
        weapons[kind].crate_payload = 1;
    }
}

}  // namespace wh::sim::setup::weapon_defaults
