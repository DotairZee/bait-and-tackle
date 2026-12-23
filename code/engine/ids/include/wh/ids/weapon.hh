// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::Weapon -- WA.exe 3.8.1's weapon kinds, 0 to 70: the place of
// each definition in the weapon table, the number the mission files and the
// match use. wh-sim plays them, wh-assets reads them from missions. From 71
// on, Bait & Tackle's own kinds: weapons of the other classic games that
// WA.exe never had, which only a B&T match holds (wh::sim::BtSetup).
#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::ids {

inline constexpr std::size_t WEAPON_COUNT = 71;
// Bait & Tackle's own kinds, after WA.exe's.
inline constexpr std::size_t BT_WEAPON_COUNT = 52;
// The kinds only crafting makes (wh::sim::CraftingSetup), after those.
inline constexpr std::size_t CRAFTED_WEAPON_COUNT = 20;
// The kinds that belong to a vehicle or a mounted gun on the map
// (wh::sim::Vehicle), which a worm has while it is in or at one, after those.
inline constexpr std::size_t MOUNTED_WEAPON_COUNT = 10;
// Every kind WA.exe never had.
inline constexpr std::size_t BT_KIND_COUNT = BT_WEAPON_COUNT + CRAFTED_WEAPON_COUNT + MOUNTED_WEAPON_COUNT;
inline constexpr std::size_t ALL_WEAPON_COUNT = WEAPON_COUNT + BT_KIND_COUNT;

// The weapon kinds, each definition's place in the table. Named as WA.exe
// names them: kind 1 has the string key GAME_BAZOOKA, kind 37
// GAME_NINJA_ROPE, and so on.
enum class Weapon : std::int32_t {
    NONE = 0,
    BAZOOKA = 1,
    HOMING_MISSILE = 2,
    MORTAR = 3,
    HOMING_PIGEON = 4,
    SHEEP_LAUNCHER = 5,
    GRENADE = 6,
    CLUSTER_BOMB = 7,
    BANANA_BOMB = 8,
    AXE = 9,
    EARTH_QUAKE = 10,
    SHOTGUN = 11,
    HANDGUN = 12,
    UZI = 13,
    MINIGUN = 14,
    LONGBOW = 15,
    FIRE_PUNCH = 16,
    DRAGON_BALL = 17,
    KAMIKAZE = 18,
    SUICIDE_BOMBER = 19,
    PROD = 20,
    DYNAMITE = 21,
    MINE = 22,
    SHEEP = 23,
    SUPER_SHEEP = 24,
    AQUA_SHEEP = 25,
    MOLE_BOMB = 26,
    AIR_STRIKE = 27,
    NAPALM_STRIKE = 28,
    POSTAL_STRIKE = 29,
    MINE_STRIKE = 30,
    MOLE_SQUADRON = 31,
    BLOW_TORCH = 32,
    PNEUMATIC_DRILL = 33,
    GIRDER = 34,
    BASEBALL_BAT = 35,
    BRIDGEKIT = 36,
    NINJA_ROPE = 37,
    BUNGEE = 38,
    PARACHUTE = 39,
    TELEPORT = 40,
    SCALES = 41,
    SUPER_BANANA = 42,
    HOLY_GRENADE = 43,
    FLAME_THROWER = 44,
    SALLY_ARMY = 45,
    MB_BOMB = 46,
    PETROL_BOMB = 47,
    SKUNK = 48,
    MING_VASE = 49,
    SHEEP_STRIKE = 50,
    CARPET_BOMB = 51,
    MAD_COW = 52,
    OLD_WOMAN = 53,
    DONKEY = 54,
    NUCLEAR_BOMB = 55,
    ARMAGEDDON = 56,
    SKIP_GO = 57,
    SURRENDER = 58,
    SELECT_WORM = 59,
    FREEZE = 60,
    MAGIC_BULLET = 61,
    JET_PACK = 62,
    LOWGRAVITY = 63,
    FASTWALK = 64,
    LASERSIGHT = 65,
    INVISIBILITY = 66,
    DAMAGEX2 = 67,
    CRATESPY = 68,
    DOUBLE_TIME = 69,
    CRATE_SHOWER = 70,

    // Bait & Tackle's: Worms 2's weapons that WA.exe never had (its Sheep
    // Strike and Nuclear Bomb are WA's own kinds in another version)...
    HOMING_CLUSTER_BOMB = 71,
    HOMING_AIR_STRIKE = 72,
    CLONED_SHEEP = 73,
    // ...and the later games'.
    BOOMERANG = 74,
    STICKY_GRENADE = 75,
    SENTRY_GUN = 76,
    BUFFALO_OF_LIES = 77,
    BLACK_HOLE_GRENADE = 78,
    BUNKER_BUSTER = 79,
    SUPER_BUNKER_BUSTER = 80,
    GAS_PUMP = 81,
    POISON_STRIKE = 82,
    FERRETS = 83,
    TERMITES = 84,
    GAS_GRENADE = 85,
    OMG_STRIKE = 86,
    WORSHIP = 87,
    ELECTROMAGNET = 88,
    PHONE_BATTERY = 89,
    UNWANTED_PRESENT = 90,
    MARKED_FOR_DEATH = 91,
    STEAL = 92,
    LIGHTNING_STRIKE = 93,
    EMERGENCY_TELEPORT = 94,
    SHEEP_ON_A_ROPE = 95,
    MOLE_GRENADE = 96,
    CHAINSAW = 97,
    MEGA_MORTAR = 98,
    WHOOPSIE_CUSHION = 99,
    WINGED_MONKEY = 100,
    BOGGY_B = 101,
    BOVINE_BLITZ = 102,
    TELEPORT_GUN = 103,
    TELESWAP = 104,
    TELESHIELD = 105,
    KNOCK_OUT = 106,
    CRATE_STRIKE = 107,
    EQUALISER = 108,
    GRAVEDIGGER = 109,
    WORM_CHARM = 110,
    DRONE = 111,
    TASTY_WORM_LICK = 112,
    WORM_STINGER = 113,
    W1_ROCKET = 114,
    NORAS_VIRUS = 115,
    CANNED_HEAT = 116,
    HAILEYS_COMET = 117,
    DICE_BOMB = 118,
    CRACKER_JACK = 119,
    VOODOO_DOLL = 120,
    FLARE = 121,
    EMP_GRENADE = 122,

    // The crafted kinds: Worms W.M.D's, each another weapon with something
    // changed (crafted_from). None is ever in a scheme or a crate; a match
    // with crafting on makes them from parts.
    TRIPLE_BARREL_SHOTGUN = WEAPON_COUNT + BT_WEAPON_COUNT,
    LASER_SHOTGUN,
    MEGA_PUNCH,
    ALLOY_BAT,
    DOUBLE_PROD,
    FURIOUS_PROD,
    BAZOOKA_PIE,
    HOMING_CLUSTILE,
    CLUSTER_BOMB_MK2,
    DELAYED_CLUSTERS,
    HOLY_MINE_GRENADE,
    POISONED_DYNAMITE,
    BARBECUED_SHEEP,
    SUPER_FLATULENCE_SHEEP,
    AGILE_OLD_LADY,
    DEMON_STRIKE,
    STINKING_CARPET_BOMB,
    FULL_BLOW_TORCH,
    SAFE_TELEPORT,
    WORMAGEDDON,

    // The vehicles' and the mounted guns', in the order of wh::sim::VehicleKind.
    // None is ever in a scheme, a crate or a worm's own hands.
    TANK_GUN = WEAPON_COUNT + BT_WEAPON_COUNT + CRAFTED_WEAPON_COUNT,
    HELICOPTER_GUN,
    MECH_SLAM,
    BOAT_DRILL,
    ROCKET_FLIP,
    MOUNTED_MACHINE_GUN,
    MOUNTED_SNIPER_RIFLE,
    MOUNTED_MORTAR,
    MOUNTED_FLAMETHROWER,
    DUBSTEP_GUN,
};

// A kind's place in a table of weapon_count entries.
constexpr std::size_t weapon_index(Weapon kind) { return static_cast<std::size_t>(std::to_underlying(kind)); }

// Whether a kind is one of Bait & Tackle's own.
constexpr bool bt_weapon(Weapon kind) {
    const std::size_t index = weapon_index(kind);
    return index >= WEAPON_COUNT && index < ALL_WEAPON_COUNT;
}

// A Bait & Tackle kind's place in a table of BT_KIND_COUNT entries; the first
// BT_WEAPON_COUNT are the kinds a scheme stocks, then the crafted ones, then
// the mounted ones.
constexpr std::size_t bt_weapon_index(Weapon kind) { return weapon_index(kind) - WEAPON_COUNT; }

// Whether only crafting makes the kind.
constexpr bool crafted_weapon(Weapon kind) {
    return bt_weapon(kind) && bt_weapon_index(kind) >= BT_WEAPON_COUNT &&
           bt_weapon_index(kind) < BT_WEAPON_COUNT + CRAFTED_WEAPON_COUNT;
}

// Whether the kind belongs to a vehicle or a mounted gun.
constexpr bool mounted_weapon(Weapon kind) {
    return bt_weapon(kind) && bt_weapon_index(kind) >= BT_WEAPON_COUNT + CRAFTED_WEAPON_COUNT;
}

// The weapon a crafted kind is made after, which it is aimed, held and used
// like; any other kind itself.
constexpr Weapon crafted_from(Weapon kind) {
    switch (kind) {
    case Weapon::TRIPLE_BARREL_SHOTGUN:
    case Weapon::LASER_SHOTGUN:
        return Weapon::SHOTGUN;
    case Weapon::MEGA_PUNCH:
        return Weapon::FIRE_PUNCH;
    case Weapon::ALLOY_BAT:
        return Weapon::BASEBALL_BAT;
    case Weapon::DOUBLE_PROD:
    case Weapon::FURIOUS_PROD:
        return Weapon::PROD;
    case Weapon::BAZOOKA_PIE:
        return Weapon::BAZOOKA;
    case Weapon::HOMING_CLUSTILE:
        return Weapon::HOMING_MISSILE;
    case Weapon::CLUSTER_BOMB_MK2:
    case Weapon::DELAYED_CLUSTERS:
        return Weapon::CLUSTER_BOMB;
    case Weapon::HOLY_MINE_GRENADE:
        return Weapon::HOLY_GRENADE;
    case Weapon::POISONED_DYNAMITE:
        return Weapon::DYNAMITE;
    case Weapon::BARBECUED_SHEEP:
        return Weapon::SHEEP;
    case Weapon::SUPER_FLATULENCE_SHEEP:
        return Weapon::SUPER_SHEEP;
    case Weapon::AGILE_OLD_LADY:
        return Weapon::OLD_WOMAN;
    case Weapon::DEMON_STRIKE:
        return Weapon::AIR_STRIKE;
    case Weapon::STINKING_CARPET_BOMB:
        return Weapon::CARPET_BOMB;
    case Weapon::FULL_BLOW_TORCH:
        return Weapon::BLOW_TORCH;
    case Weapon::SAFE_TELEPORT:
        return Weapon::TELEPORT;
    case Weapon::WORMAGEDDON:
        return Weapon::ARMAGEDDON;
    default:
        return kind;
    }
}

}  // namespace wh::ids
