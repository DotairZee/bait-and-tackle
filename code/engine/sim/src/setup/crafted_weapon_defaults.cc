// SPDX-License-Identifier: GPL-3.0-or-later
// The crafted kinds are Worms W.M.D's, each a WA weapon with what W.M.D
// changes in its own changed as much: a figure W.M.D raises by a fifth over
// its base is WA's raised by a fifth.
#include <setup/crafted_weapon_defaults.hh>

#include <weapons/walking_shot.hh>
#include <weapons/weapon_settings.hh>

#include <wh/ids/weapon.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/projectile.hh>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim::setup::weapon_defaults {

namespace {

// The Triple Barrel Shotgun has a third shot, each weaker; the Laser Sighted
// Shotgun shows where it points; both push harder than the Shotgun.
constexpr std::int32_t TRIPLE_SHOTS = 3;
constexpr std::int32_t TRIPLE_DAMAGE = 20;
constexpr std::int32_t CRAFTED_SHOTGUN_PUSH_PERCENT = 120;

constexpr std::int32_t MEGA_PUNCH_DAMAGE = 35;
constexpr std::int32_t MEGA_PUNCH_STRENGTH = 82;
constexpr std::int32_t ALLOY_BAT_DAMAGE = 40;
constexpr std::int32_t ALLOY_BAT_STRENGTH = 140;
constexpr std::int32_t DOUBLE_PRODS = 2;
constexpr std::int32_t FURIOUS_PROD_DAMAGE = 1;
constexpr std::int32_t FURIOUS_PROD_STRENGTH = 7;

// Fires: the Bazooka Pie's and the Barbecued Sheep's, the Demon Strike's and
// Wormageddon's. They spread and burn as the Napalm Strike's do.
constexpr std::int32_t PIE_FLAMES = 16;
constexpr std::int32_t STRIKE_FLAMES = 10;
constexpr std::int32_t FIRE_SPREAD_MS = 100;
constexpr std::int32_t FIRE_LIFETIME_MS = 5000;

// Clusters: the Homing Clustile's four away from what it hit, the Mk2's ten,
// the Delayed Clusters' eight, which bounce and lie a while before they go
// off.
constexpr std::int32_t CLUSTILE_BLAST = 45;
constexpr std::int32_t CLUSTILE_CLUSTERS = 4;
constexpr std::int32_t MK2_CLUSTERS = 10;
constexpr std::int32_t MK2_SPEED_PERCENT = 34;
constexpr std::int32_t MK2_SPREAD_PERCENT = 32;
constexpr std::int32_t MK2_TURN_DEGREES = 43;
constexpr std::int32_t DELAYED_CLUSTERS_THROWN = 8;
constexpr std::int32_t DELAYED_BLAST = 27;
constexpr std::int32_t DELAYED_SPEED_PERCENT = 23;
constexpr std::int32_t DELAYED_SPREAD_PERCENT = 21;
constexpr std::int32_t DELAYED_TURN_DEGREES = 39;
constexpr std::int32_t DELAYED_FUSE_MS = 2000;
constexpr std::int32_t DELAYED_BOUNCE_PERCENT = 40;
constexpr std::int32_t AWAY_FROM_THE_HIT = -1;

// Clouds of the Gas Grenade's gas.
constexpr std::int32_t GAS_STRENGTH = 5;
constexpr std::int32_t DYNAMITE_CLOUDS = 22;
// At each of a bomb's blasts, up to six.
constexpr std::int32_t CARPET_CLOUDS = 2;
constexpr std::int32_t RAIN_CLOUDS = 4;

constexpr std::int32_t HOLY_MINES = 3;
constexpr std::int32_t MINE_SPEED_PERCENT = 35;
constexpr std::int32_t MINE_SPREAD_PERCENT = 20;
constexpr std::int32_t MINE_TURN_DEGREES = 24;

// The Barbecued Sheep, heavier, jumps less far.
constexpr std::int32_t BARBECUED_JUMP_POWER = 79;
// The Super Flatulence Sheep leaves its gas behind it once it is clear of the
// worm that let it go.
constexpr std::int32_t FLATULENCE_BLAST = 70;
constexpr std::int32_t FLATULENCE_DELAY_MS = 1000;
constexpr std::int32_t FLATULENCE_STRENGTH = 2;
constexpr std::int32_t AGILE_WALK_PERCENT = 61;

constexpr std::int32_t FULL_TORCH_MS = 6500;
constexpr std::int32_t FULL_TORCH_DAMAGE = 20;
constexpr std::int32_t SAFE_RETREAT_MS = 10000;

void set_fire(ShotSet& shots, std::int32_t flames) {
    shots.fragments[fragment::KIND] = std::to_underlying(Fragments::FIRE);
    shots.fragments[fire_fragment::FLAMES] = flames;
    shots.fragments[fire_fragment::SPREAD_MS] = FIRE_SPREAD_MS;
    shots.fragments[fire_fragment::LIFETIME_MS] = FIRE_LIFETIME_MS;
}

void set_gas(ShotSet& shots, std::int32_t clouds) {
    shots.fragments[fragment::KIND] = std::to_underlying(Fragments::GAS);
    shots.fragments[gas_fragment::CLOUDS] = clouds;
    shots.fragments[gas_fragment::AMOUNT] = GAS_STRENGTH;
}

void triple_barrel_shotgun(WeaponDef& weapon) {
    weapon.shot_limit = TRIPLE_SHOTS;
    change_weapon_settings<GunSettings>(weapon, [](GunSettings& gun) {
        gun.damage = TRIPLE_DAMAGE;
        gun.push_percent = CRAFTED_SHOTGUN_PUSH_PERCENT;
    });
}

// Its sight is only drawn: the match view shows it as it does Laser Sight's.
void laser_shotgun(WeaponDef& weapon) {
    change_weapon_settings<GunSettings>(weapon,
                                        [](GunSettings& gun) { gun.push_percent = CRAFTED_SHOTGUN_PUSH_PERCENT; });
}

void mega_punch(WeaponDef& weapon) {
    change_weapon_settings<FirePunchSettings>(weapon, [](FirePunchSettings& punch) {
        punch.damage = MEGA_PUNCH_DAMAGE;
        punch.strength = MEGA_PUNCH_STRENGTH;
    });
}

// The Baseball Bat keeps its damage in its options and its push after them.
void alloy_bat(WeaponDef& weapon) {
    weapon.options = ALLOY_BAT_DAMAGE;
    weapon.parameter = ALLOY_BAT_STRENGTH;
}

void double_prod(WeaponDef& weapon) { weapon.shot_limit = DOUBLE_PRODS; }

void furious_prod(WeaponDef& weapon) {
    change_weapon_settings<ProdSettings>(weapon, [](ProdSettings& prod) {
        prod.damage = FURIOUS_PROD_DAMAGE;
        prod.strength = FURIOUS_PROD_STRENGTH;
    });
}

void bazooka_pie(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) { set_fire(launch.shots, PIE_FLAMES); });
}

// The Homing Missile, with the Cluster Bomb's clusters thrown back off what
// it hits.
void homing_clustile(WeaponDef& weapon, const WeaponDef& cluster_bomb) {
    const ShotSet clusters = weapon_settings<LaunchSettings>(cluster_bomb).shots;
    change_weapon_settings<LaunchSettings>(weapon, [&clusters](LaunchSettings& launch) {
        const std::int32_t launch_sound = launch.shots.fragments[fragment::SOUND];
        launch.shots.first_shot.explosion_size = CLUSTILE_BLAST;
        launch.shots.second_shot = clusters.second_shot;
        launch.shots.fragments = clusters.fragments;
        launch.shots.fragments[fragment::SOUND] = launch_sound;
        launch.shots.fragments[fragment::COUNT] = CLUSTILE_CLUSTERS;
        launch.shots.fragments[fragment::DEGREES] = AWAY_FROM_THE_HIT;
        launch.shots.fragments[fragment::SPEED_PERCENT] = MK2_SPEED_PERCENT;
        launch.shots.fragments[fragment::SPEED_SPREAD_PERCENT] = MK2_SPREAD_PERCENT;
        launch.shots.fragments[fragment::TURN_DEGREES] = MK2_TURN_DEGREES;
    });
}

void cluster_bomb_mk2(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        launch.shots.fragments[fragment::COUNT] = MK2_CLUSTERS;
        launch.shots.fragments[fragment::SPEED_PERCENT] = MK2_SPEED_PERCENT;
        launch.shots.fragments[fragment::SPEED_SPREAD_PERCENT] = MK2_SPREAD_PERCENT;
        launch.shots.fragments[fragment::TURN_DEGREES] = MK2_TURN_DEGREES;
    });
}

void delayed_clusters(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        launch.shots.fragments[fragment::COUNT] = DELAYED_CLUSTERS_THROWN;
        launch.shots.fragments[fragment::SPEED_PERCENT] = DELAYED_SPEED_PERCENT;
        launch.shots.fragments[fragment::SPEED_SPREAD_PERCENT] = DELAYED_SPREAD_PERCENT;
        launch.shots.fragments[fragment::TURN_DEGREES] = DELAYED_TURN_DEGREES;
        ShotConfig& cluster = launch.shots.second_shot;
        // Nothing it touches sets it off.
        cluster.hits = 0;
        cluster.explosion_size = DELAYED_BLAST;
        cluster.fuse_ms = DELAYED_FUSE_MS;
        cluster.bounce_percent = DELAYED_BOUNCE_PERCENT;
    });
}

void poisoned_dynamite(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon,
                                           [](LaunchSettings& launch) { set_gas(launch.shots, DYNAMITE_CLOUDS); });
}

void barbecued_sheep(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        set_fire(launch.shots, PIE_FLAMES);
        ShotJump jump = stuck_jump(launch.shots.first_shot);
        jump.power = BARBECUED_JUMP_POWER;
        set_stuck_jump(launch.shots.first_shot, jump);
    });
}

void super_flatulence_sheep(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& sheep = launch.shots.first_shot;
        sheep.explosion_size = FLATULENCE_BLAST;
        sheep.gas_delay_ms = FLATULENCE_DELAY_MS;
        sheep.gas_strength = FLATULENCE_STRENGTH;
    });
}

void agile_old_lady(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(
        weapon, [](LaunchSettings& launch) { set_walk_speed_percent(launch.shots.first_shot, AGILE_WALK_PERCENT); });
}

void demon_strike(WeaponDef& weapon) {
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        set_fire(shots, STRIKE_FLAMES);
        set_drop_shots(strike, shots);
    });
}

void stinking_carpet_bomb(WeaponDef& weapon) {
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        set_gas(shots, CARPET_CLOUDS);
        set_drop_shots(strike, shots);
    });
}

void full_blow_torch(WeaponDef& weapon) {
    change_weapon_settings<ToolSettings>(weapon, [](ToolSettings& torch) {
        torch.tool_ms = FULL_TORCH_MS;
        torch.damage = FULL_TORCH_DAMAGE;
    });
}

void safe_teleport(WeaponDef& weapon) { weapon.retreat_time = SAFE_RETREAT_MS; }

// Armageddon's rain, each meteor burning and stinking where it lands.
void wormageddon(WeaponDef& weapon) {
    change_weapon_settings<ArmageddonSettings>(weapon, [](ArmageddonSettings& settings) {
        set_fire(settings.rain, STRIKE_FLAMES);
        settings.rain.fragments[fragment::KIND] = std::to_underlying(Fragments::FIRE_AND_GAS);
        settings.rain.fragments[fire_fragment::CLOUDS] = RAIN_CLOUDS;
    });
}

// What makes a crafted kind differ from the weapon it is made after.
void change(Weapon kind, WeaponDef& weapon, const std::array<WeaponDef, WEAPON_COUNT>& wa) {
    switch (kind) {
    case Weapon::TRIPLE_BARREL_SHOTGUN:
        triple_barrel_shotgun(weapon);
        return;
    case Weapon::LASER_SHOTGUN:
        laser_shotgun(weapon);
        return;
    case Weapon::MEGA_PUNCH:
        mega_punch(weapon);
        return;
    case Weapon::ALLOY_BAT:
        alloy_bat(weapon);
        return;
    case Weapon::DOUBLE_PROD:
        double_prod(weapon);
        return;
    case Weapon::FURIOUS_PROD:
        furious_prod(weapon);
        return;
    case Weapon::BAZOOKA_PIE:
        bazooka_pie(weapon);
        return;
    case Weapon::HOMING_CLUSTILE:
        homing_clustile(weapon, wa[ids::weapon_index(Weapon::CLUSTER_BOMB)]);
        return;
    case Weapon::CLUSTER_BOMB_MK2:
        cluster_bomb_mk2(weapon);
        return;
    case Weapon::DELAYED_CLUSTERS:
        delayed_clusters(weapon);
        return;
    case Weapon::HOLY_MINE_GRENADE:
        holy_mine_grenade(weapon);
        return;
    case Weapon::POISONED_DYNAMITE:
        poisoned_dynamite(weapon);
        return;
    case Weapon::BARBECUED_SHEEP:
        barbecued_sheep(weapon);
        return;
    case Weapon::SUPER_FLATULENCE_SHEEP:
        super_flatulence_sheep(weapon);
        return;
    case Weapon::AGILE_OLD_LADY:
        agile_old_lady(weapon);
        return;
    case Weapon::DEMON_STRIKE:
        demon_strike(weapon);
        return;
    case Weapon::STINKING_CARPET_BOMB:
        stinking_carpet_bomb(weapon);
        return;
    case Weapon::FULL_BLOW_TORCH:
        full_blow_torch(weapon);
        return;
    case Weapon::SAFE_TELEPORT:
        safe_teleport(weapon);
        return;
    default:
        wormageddon(weapon);
        return;
    }
}

}  // namespace

void holy_mine_grenade(WeaponDef& weapon) {
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        launch.shots.fragments[fragment::KIND] = std::to_underlying(Fragments::MINES);
        launch.shots.fragments[fragment::COUNT] = HOLY_MINES;
        launch.shots.fragments[fragment::SPEED_PERCENT] = MINE_SPEED_PERCENT;
        launch.shots.fragments[fragment::SPEED_SPREAD_PERCENT] = MINE_SPREAD_PERCENT;
        launch.shots.fragments[fragment::TURN_DEGREES] = MINE_TURN_DEGREES;
    });
}

void fill_crafted_defaults(std::array<WeaponDef, BT_KIND_COUNT>& weapons,
                           const std::array<WeaponDef, WEAPON_COUNT>& wa) {
    for (std::size_t index = BT_WEAPON_COUNT; index < BT_WEAPON_COUNT + ids::CRAFTED_WEAPON_COUNT; ++index) {
        const Weapon kind = weapon_kind(WEAPON_COUNT + index);
        WeaponDef& weapon = weapons[index];
        weapon = wa[ids::weapon_index(ids::crafted_from(kind))];
        change(kind, weapon, wa);
        weapon.drop_weight = 0;
        weapon.crate_payload = 1;
    }
}

}  // namespace wh::sim::setup::weapon_defaults
