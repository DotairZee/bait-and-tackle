// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/schemes/bt_schemes.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "schemes/scheme_stock.hh"

namespace wh::game {

namespace {

using assets::SchemeSuperWeapon;
using assets::SchemeWeapon;
using ids::Weapon;
using match_setup::SchemeRule;
using sim::PartSupply;
using sim::SuddenDeathStart;

constexpr std::uint8_t ENDLESS = 10;

struct Rules {
    std::uint8_t worm_energy = 100;
    std::uint8_t round_minutes = 15;
    std::uint8_t turn_seconds = 45;
    // The chance in percent of each kind of crate after a turn, and the health
    // in one.
    std::uint8_t weapon_crates = 0;
    std::uint8_t health_crates = 0;
    std::uint8_t utility_crates = 0;
    std::uint8_t crate_energy = 25;
};

template <typename Kind>
struct Row {
    Kind weapon;
    Stock stock;
};

using WaRow = Row<SchemeWeapon>;
using SuperRow = Row<SchemeSuperWeapon>;
using BtRow = Row<Weapon>;

struct Scheme {
    std::string_view name;
    std::string_view about;
    Rules rules;
    std::span<const WaRow> wa;
    std::span<const SuperRow> super;
    std::span<const BtRow> bt;
    sim::SuddenDeathRule sudden_death{};
    sim::CraftingSetup crafting{};
    sim::VehicleSetup vehicles{};
};

// Tackle Box: Intermediate with one or two of each kind of Bait & Tackle's
// weapons beside WA's. The strongest come in crates alone.
constexpr std::array TACKLE_BOX_WA{
    WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::GRENADE, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::SHOTGUN, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::FIRE_PUNCH, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::MORTAR, {3, 0, 1}},
    WaRow{SchemeWeapon::CLUSTER_BOMB, {3, 0, 2}},
    WaRow{SchemeWeapon::HOMING_MISSILE, {1, 1, 2}},
    WaRow{SchemeWeapon::MINE, {2, 0, 1}},
    WaRow{SchemeWeapon::DYNAMITE, {1, 1, 1}},
    WaRow{SchemeWeapon::SHEEP, {1, 1, 1}},
    WaRow{SchemeWeapon::AIR_STRIKE, {1, 4, 1}},
    WaRow{SchemeWeapon::BASEBALL_BAT, {1, 2, 1}},
    WaRow{SchemeWeapon::BANANA_BOMB, {0, 0, 1}},
    WaRow{SchemeWeapon::HOLY_GRENADE, {0, 0, 1}},
    WaRow{SchemeWeapon::BLOW_TORCH, {3, 0, 1}},
    WaRow{SchemeWeapon::PNEUMATIC_DRILL, {2, 0, 1}},
    WaRow{SchemeWeapon::GIRDER, {2, 0, 1}},
    WaRow{SchemeWeapon::NINJA_ROPE, {5, 0, 1}},
    WaRow{SchemeWeapon::PARACHUTE, {2, 0, 0}},
    WaRow{SchemeWeapon::BUNGEE, {2, 0, 0}},
    WaRow{SchemeWeapon::TELEPORT, {2, 0, 1}},
};
constexpr std::array TACKLE_BOX_BT{
    BtRow{Weapon::STICKY_GRENADE, {3, 0, 2}},
    BtRow{Weapon::BOOMERANG, {2, 0, 1}},
    BtRow{Weapon::MOLE_GRENADE, {1, 0, 1}},
    BtRow{Weapon::DICE_BOMB, {2, 0, 2}},
    BtRow{Weapon::MEGA_MORTAR, {1, 1, 2}},
    BtRow{Weapon::CHAINSAW, {1, 1, 2}},
    BtRow{Weapon::CANNED_HEAT, {1, 2, 2}},
    BtRow{Weapon::WORM_STINGER, {1, 1, 1}},
    BtRow{Weapon::SENTRY_GUN, {1, 2, 1}},
    BtRow{Weapon::PHONE_BATTERY, {1, 3, 1}},
    BtRow{Weapon::BUFFALO_OF_LIES, {1, 3, 1}},
    BtRow{Weapon::BUNKER_BUSTER, {1, 3, 2}},
    BtRow{Weapon::TELEPORT_GUN, {1, 0, 1}},
    BtRow{Weapon::DRONE, {1, 0, 1}},
    BtRow{Weapon::HOMING_CLUSTER_BOMB, {0, 0, 1}},
    BtRow{Weapon::TASTY_WORM_LICK, {0, 0, 1}},
    BtRow{Weapon::CRACKER_JACK, {0, 0, 1}},
    BtRow{Weapon::UNWANTED_PRESENT, {0, 0, 1}},
    BtRow{Weapon::BLACK_HOLE_GRENADE, {0, 0, 1}},
    BtRow{Weapon::HAILEYS_COMET, {0, 0, 1}},
    BtRow{Weapon::BOGGY_B, {0, 0, 1}},
    BtRow{Weapon::BOVINE_BLITZ, {0, 0, 1}},
    BtRow{Weapon::LIGHTNING_STRIKE, {0, 0, 1}},
    BtRow{Weapon::EQUALISER, {0, 0, 1}},
};

// Workshop: a bare kit, and a bench that makes the rest. The odds and ends in
// stock are worth more broken down than used.
constexpr std::array WORKSHOP_WA{
    WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::GRENADE, {5, 0, 2}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},    WaRow{SchemeWeapon::FIRE_PUNCH, {3, 0, 1}},
    WaRow{SchemeWeapon::SHOTGUN, {3, 0, 1}},       WaRow{SchemeWeapon::CLUSTER_BOMB, {2, 0, 2}},
    WaRow{SchemeWeapon::MINE, {2, 0, 2}},          WaRow{SchemeWeapon::SHEEP, {1, 1, 2}},
    WaRow{SchemeWeapon::DYNAMITE, {0, 0, 1}},      WaRow{SchemeWeapon::HOMING_MISSILE, {1, 1, 1}},
    WaRow{SchemeWeapon::BASEBALL_BAT, {0, 0, 1}},  WaRow{SchemeWeapon::BLOW_TORCH, {2, 0, 1}},
    WaRow{SchemeWeapon::GIRDER, {2, 0, 1}},        WaRow{SchemeWeapon::NINJA_ROPE, {3, 0, 1}},
    WaRow{SchemeWeapon::PARACHUTE, {1, 0, 0}},     WaRow{SchemeWeapon::TELEPORT, {1, 0, 1}},
};
constexpr std::array WORKSHOP_BT{
    BtRow{Weapon::STICKY_GRENADE, {1, 0, 2}}, BtRow{Weapon::SENTRY_GUN, {1, 2, 1}},
    BtRow{Weapon::BUNKER_BUSTER, {0, 0, 1}},  BtRow{Weapon::UNWANTED_PRESENT, {0, 0, 1}},
    BtRow{Weapon::WORM_STINGER, {0, 0, 1}},   BtRow{Weapon::DRONE, {1, 0, 1}},
};

// Motor Pool: the vehicles and the guns do the work, and what the worms carry
// is for breaking them or getting to them.
constexpr std::array MOTOR_POOL_WA{
    WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::GRENADE, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::SHOTGUN, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::FIRE_PUNCH, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},    WaRow{SchemeWeapon::HOMING_MISSILE, {2, 0, 2}},
    WaRow{SchemeWeapon::CLUSTER_BOMB, {2, 0, 1}},  WaRow{SchemeWeapon::DYNAMITE, {1, 1, 2}},
    WaRow{SchemeWeapon::MINE, {3, 0, 2}},          WaRow{SchemeWeapon::AIR_STRIKE, {1, 3, 1}},
    WaRow{SchemeWeapon::BLOW_TORCH, {2, 0, 0}},    WaRow{SchemeWeapon::GIRDER, {3, 0, 1}},
    WaRow{SchemeWeapon::NINJA_ROPE, {3, 0, 1}},    WaRow{SchemeWeapon::PARACHUTE, {2, 0, 0}},
    WaRow{SchemeWeapon::TELEPORT, {2, 0, 1}},
};
constexpr std::array MOTOR_POOL_BT{
    BtRow{Weapon::STICKY_GRENADE, {3, 0, 2}}, BtRow{Weapon::MEGA_MORTAR, {2, 0, 2}},
    BtRow{Weapon::BUNKER_BUSTER, {2, 1, 2}},  BtRow{Weapon::ELECTROMAGNET, {1, 0, 1}},
    BtRow{Weapon::TELEPORT_GUN, {2, 0, 1}},   BtRow{Weapon::PHONE_BATTERY, {1, 3, 1}},
    BtRow{Weapon::HAILEYS_COMET, {0, 0, 1}},  BtRow{Weapon::W1_ROCKET, {0, 0, 1}},
};

// Overboard: healthy worms, few of the weapons do much harm, and nearly all of
// them shove. The water does the rest.
constexpr std::array OVERBOARD_WA{
    WaRow{SchemeWeapon::FIRE_PUNCH, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::DRAGON_BALL, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},       WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::GRENADE, {3, 0, 1}},          WaRow{SchemeWeapon::LONGBOW, {3, 0, 1}},
    WaRow{SchemeWeapon::BASEBALL_BAT, {2, 1, 2}},     WaRow{SchemeWeapon::MINE, {3, 0, 2}},
    WaRow{SchemeWeapon::GIRDER, {1, 0, 0}},           WaRow{SchemeWeapon::PNEUMATIC_DRILL, {2, 0, 1}},
    WaRow{SchemeWeapon::NINJA_ROPE, {5, 1, 1}},       WaRow{SchemeWeapon::PARACHUTE, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::BUNGEE, {3, 0, 0}},           WaRow{SchemeWeapon::TELEPORT, {1, 0, 1}},
};
constexpr std::array OVERBOARD_BT{
    BtRow{Weapon::BOOMERANG, {3, 0, 1}},
    BtRow{Weapon::CRACKER_JACK, {1, 2, 2}},
    BtRow{Weapon::BOGGY_B, {1, 3, 1}},
    BtRow{Weapon::NORAS_VIRUS, {1, 2, 1}},
    BtRow{Weapon::KNOCK_OUT, {1, 2, 1}},
    BtRow{Weapon::BLACK_HOLE_GRENADE, {1, 5, 1}},
    BtRow{Weapon::TELEPORT_GUN, {2, 0, 1}},
    BtRow{Weapon::TELESWAP, {1, 0, 1}},
    BtRow{Weapon::EMERGENCY_TELEPORT, {1, 4, 0}},
    BtRow{Weapon::TERMITES, {2, 0, 1}},
};

// Menagerie: nearly everything that hurts is alive.
constexpr std::array MENAGERIE_WA{
    WaRow{SchemeWeapon::GRENADE, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::SHOTGUN, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},    WaRow{SchemeWeapon::SHEEP, {3, 0, 2}},
    WaRow{SchemeWeapon::SKUNK, {1, 1, 1}},         WaRow{SchemeWeapon::MOLE_BOMB, {2, 0, 2}},
    WaRow{SchemeWeapon::HOMING_PIGEON, {1, 2, 1}}, WaRow{SchemeWeapon::SHEEP_LAUNCHER, {1, 2, 1}},
    WaRow{SchemeWeapon::MAD_COW, {1, 3, 1}},       WaRow{SchemeWeapon::SUPER_SHEEP, {0, 0, 1}},
    WaRow{SchemeWeapon::GIRDER, {2, 0, 0}},        WaRow{SchemeWeapon::NINJA_ROPE, {4, 0, 0}},
    WaRow{SchemeWeapon::PARACHUTE, {2, 0, 0}},     WaRow{SchemeWeapon::TELEPORT, {2, 0, 0}},
};
constexpr std::array MENAGERIE_SUPER{
    SuperRow{SchemeSuperWeapon::SHEEP_STRIKE, {0, 0, 1}},
    SuperRow{SchemeSuperWeapon::MOLE_SQUADRON, {0, 0, 1}},
};
constexpr std::array MENAGERIE_BT{
    BtRow{Weapon::MOLE_GRENADE, {1, 0, 2}},    BtRow{Weapon::SHEEP_ON_A_ROPE, {2, 0, 2}},
    BtRow{Weapon::TERMITES, {2, 0, 1}},        BtRow{Weapon::TASTY_WORM_LICK, {1, 1, 1}},
    BtRow{Weapon::WORM_STINGER, {2, 0, 2}},    BtRow{Weapon::FERRETS, {1, 1, 2}},
    BtRow{Weapon::BUFFALO_OF_LIES, {1, 2, 1}}, BtRow{Weapon::WINGED_MONKEY, {1, 3, 1}},
    BtRow{Weapon::CLONED_SHEEP, {0, 0, 1}},    BtRow{Weapon::BOVINE_BLITZ, {0, 0, 1}},
};

// Slow Burn: gas, fire and curses, which take a little each turn, against
// healthy worms and many health crates, which cure.
constexpr std::array SLOW_BURN_WA{
    WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::SHOTGUN, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},    WaRow{SchemeWeapon::FIRE_PUNCH, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PETROL_BOMB, {3, 0, 2}},   WaRow{SchemeWeapon::SKUNK, {1, 0, 1}},
    WaRow{SchemeWeapon::FLAME_THROWER, {1, 2, 1}}, WaRow{SchemeWeapon::NAPALM_STRIKE, {1, 4, 1}},
    WaRow{SchemeWeapon::MINE, {2, 0, 1}},          WaRow{SchemeWeapon::BLOW_TORCH, {3, 0, 0}},
    WaRow{SchemeWeapon::GIRDER, {3, 0, 1}},        WaRow{SchemeWeapon::NINJA_ROPE, {4, 0, 0}},
    WaRow{SchemeWeapon::PARACHUTE, {2, 0, 0}},     WaRow{SchemeWeapon::TELEPORT, {2, 0, 1}},
};
constexpr std::array SLOW_BURN_BT{
    BtRow{Weapon::GAS_GRENADE, {2, 0, 2}},      BtRow{Weapon::WHOOPSIE_CUSHION, {2, 0, 2}},
    BtRow{Weapon::NORAS_VIRUS, {2, 0, 1}},      BtRow{Weapon::GAS_PUMP, {1, 2, 1}},
    BtRow{Weapon::W1_ROCKET, {1, 3, 1}},        BtRow{Weapon::POISON_STRIKE, {1, 5, 1}},
    BtRow{Weapon::MARKED_FOR_DEATH, {1, 3, 1}}, BtRow{Weapon::UNWANTED_PRESENT, {1, 1, 1}},
    BtRow{Weapon::WORM_CHARM, {1, 0, 1}},       BtRow{Weapon::WORSHIP, {1, 3, 1}},
    BtRow{Weapon::VOODOO_DOLL, {0, 0, 1}},
};

// Full House: for a crowd, of six teams or more. Quick turns, frail worms, and
// weapons that reach several at once, one of each.
constexpr std::array FULL_HOUSE_WA{
    WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::GRENADE, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::SHOTGUN, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::FIRE_PUNCH, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},    WaRow{SchemeWeapon::CLUSTER_BOMB, {2, 0, 2}},
    WaRow{SchemeWeapon::PETROL_BOMB, {1, 1, 1}},   WaRow{SchemeWeapon::DYNAMITE, {1, 1, 1}},
    WaRow{SchemeWeapon::MINE, {1, 0, 1}},          WaRow{SchemeWeapon::AIR_STRIKE, {1, 3, 1}},
    WaRow{SchemeWeapon::BASEBALL_BAT, {1, 1, 1}},  WaRow{SchemeWeapon::NINJA_ROPE, {3, 0, 1}},
    WaRow{SchemeWeapon::PARACHUTE, {1, 0, 0}},     WaRow{SchemeWeapon::TELEPORT, {1, 0, 1}},
};
constexpr std::array FULL_HOUSE_BT{
    BtRow{Weapon::STICKY_GRENADE, {2, 0, 2}},      BtRow{Weapon::PHONE_BATTERY, {1, 2, 1}},
    BtRow{Weapon::CANNED_HEAT, {1, 1, 1}},         BtRow{Weapon::MEGA_MORTAR, {1, 1, 1}},
    BtRow{Weapon::MOLE_GRENADE, {1, 0, 1}},        BtRow{Weapon::CHAINSAW, {1, 0, 1}},
    BtRow{Weapon::GAS_GRENADE, {1, 1, 1}},         BtRow{Weapon::DICE_BOMB, {1, 0, 1}},
    BtRow{Weapon::HOMING_CLUSTER_BOMB, {0, 0, 1}}, BtRow{Weapon::BOVINE_BLITZ, {0, 0, 1}},
    BtRow{Weapon::BLACK_HOLE_GRENADE, {0, 0, 1}},
};

// Lucky Dip: next to nothing in hand, a crate every turn, and anything at all
// in it. What a worm starts with finds, fetches or calls down more of them.
constexpr std::array LUCKY_DIP_WA{
    WaRow{SchemeWeapon::BAZOOKA, {ENDLESS, 0, 0}},   WaRow{SchemeWeapon::GRENADE, {5, 0, 1}},
    WaRow{SchemeWeapon::PROD, {ENDLESS, 0, 0}},      WaRow{SchemeWeapon::NINJA_ROPE, {ENDLESS, 0, 0}},
    WaRow{SchemeWeapon::PARACHUTE, {ENDLESS, 0, 0}}, WaRow{SchemeWeapon::HOMING_MISSILE, {0, 0, 1}},
    WaRow{SchemeWeapon::MORTAR, {0, 0, 1}},          WaRow{SchemeWeapon::CLUSTER_BOMB, {0, 0, 1}},
    WaRow{SchemeWeapon::SKUNK, {0, 0, 1}},           WaRow{SchemeWeapon::PETROL_BOMB, {0, 0, 1}},
    WaRow{SchemeWeapon::BANANA_BOMB, {0, 0, 1}},     WaRow{SchemeWeapon::SHOTGUN, {2, 0, 1}},
    WaRow{SchemeWeapon::MINIGUN, {0, 0, 1}},         WaRow{SchemeWeapon::LONGBOW, {0, 0, 1}},
    WaRow{SchemeWeapon::AIR_STRIKE, {0, 0, 1}},      WaRow{SchemeWeapon::MINE, {0, 0, 1}},
    WaRow{SchemeWeapon::FIRE_PUNCH, {2, 0, 1}},      WaRow{SchemeWeapon::AXE, {0, 0, 1}},
    WaRow{SchemeWeapon::DYNAMITE, {0, 0, 1}},        WaRow{SchemeWeapon::SHEEP, {0, 0, 1}},
    WaRow{SchemeWeapon::BASEBALL_BAT, {0, 0, 1}},    WaRow{SchemeWeapon::FLAME_THROWER, {0, 0, 1}},
    WaRow{SchemeWeapon::HOLY_GRENADE, {0, 0, 1}},    WaRow{SchemeWeapon::OLD_WOMAN, {0, 0, 1}},
    WaRow{SchemeWeapon::SUPER_SHEEP, {0, 0, 1}},     WaRow{SchemeWeapon::TELEPORT, {1, 0, 1}},
    WaRow{SchemeWeapon::BLOW_TORCH, {2, 0, 1}},
};
constexpr std::array LUCKY_DIP_BT_START{
    BtRow{Weapon::BOOMERANG, {2, 0, 1}},    BtRow{Weapon::DRONE, {2, 0, 1}},       BtRow{Weapon::FLARE, {1, 0, 1}},
    BtRow{Weapon::CRATE_STRIKE, {1, 3, 1}}, BtRow{Weapon::GRAVEDIGGER, {1, 0, 1}}, BtRow{Weapon::DICE_BOMB, {2, 0, 1}},
    BtRow{Weapon::CRACKER_JACK, {1, 1, 1}},
};

constexpr std::array<Scheme, BT_SCHEMES.size()> SCHEMES{{
    {.name = "B&T: Tackle Box",
     .about = "The all-rounder: Intermediate, with one or two of most of B&T's weapons. The strongest come in crates.",
     .rules = {.weapon_crates = 40, .health_crates = 20, .utility_crates = 10},
     .wa = TACKLE_BOX_WA,
     .super = {},
     .bt = TACKLE_BOX_BT},
    {.name = "B&T: Workshop",
     .about = "Start with a bare kit and make the rest at the bench. Crates bring parts, and spare weapons break down "
              "into more.",
     .rules = {.turn_seconds = 60, .weapon_crates = 20, .health_crates = 20},
     .wa = WORKSHOP_WA,
     .super = {},
     .bt = WORKSHOP_BT,
     .crafting = {.on = true, .starting_parts = PartSupply::FEW, .part_crates = PartSupply::LOTS}},
    {.name = "B&T: Motor Pool",
     .about = "Three vehicles and two mounted guns on the map, more by parachute, and what it takes to break them.",
     .rules = {.weapon_crates = 20, .health_crates = 20},
     .wa = MOTOR_POOL_WA,
     .super = {},
     .bt = MOTOR_POOL_BT,
     .vehicles = {.vehicles = 3, .guns = 2, .drop_percent = 10}},
    {.name = "B&T: Overboard",
     .about = "Healthy worms and weapons that shove more than they hurt. Knock everyone into the water.",
     .rules = {.worm_energy = 150, .round_minutes = 10, .weapon_crates = 30, .utility_crates = 10},
     .wa = OVERBOARD_WA,
     .super = {},
     .bt = OVERBOARD_BT},
    {.name = "B&T: Menagerie",
     .about = "Sheep, moles, ferrets, buffalo, cows, and a monkey: nearly everything that hurts is alive.",
     .rules = {.weapon_crates = 40, .health_crates = 20},
     .wa = MENAGERIE_WA,
     .super = MENAGERIE_SUPER,
     .bt = MENAGERIE_BT},
    {.name = "B&T: Slow Burn",
     .about = "Gas, fire, and curses that take a little every turn. Health crates cure poison, and there are plenty.",
     .rules = {.worm_energy = 150, .weapon_crates = 30, .health_crates = 40},
     .wa = SLOW_BURN_WA,
     .super = {},
     .bt = SLOW_BURN_BT},
    {.name = "B&T: Full House",
     .about = "For six to ten teams: quick turns, and sudden death that waits for the size of the crowd.",
     .rules = {.worm_energy = 75, .turn_seconds = 30, .weapon_crates = 50, .health_crates = 20},
     .wa = FULL_HOUSE_WA,
     .super = {},
     .bt = FULL_HOUSE_BT,
     .sudden_death = {.start = SuddenDeathStart::SOFT_TIME, .turns = 0, .water_by_round = true}},
    {.name = "B&T: Lucky Dip",
     .about = "Next to nothing in hand, a crate every turn, and nearly any weapon in the game might be in it.",
     .rules = {.weapon_crates = 100},
     .wa = LUCKY_DIP_WA,
     .super = {},
     .bt = LUCKY_DIP_BT_START},
}};

const Scheme& scheme_of(BtScheme scheme) { return SCHEMES.at(std::to_underlying(scheme)); }

}  // namespace

std::string_view bt_scheme_name(BtScheme scheme) { return scheme_of(scheme).name; }

std::string_view bt_scheme_about(BtScheme scheme) { return scheme_of(scheme).about; }

std::array<std::uint8_t, assets::SCHEME_BODY_SIZE> bt_scheme_bytes(BtScheme scheme,
                                                                   match_setup::ConstSchemeBytes intermediate) {
    std::array<std::uint8_t, assets::SCHEME_BODY_SIZE> bytes{};
    std::ranges::copy(intermediate, bytes.begin());
    const Scheme& chosen = scheme_of(scheme);

    const Rules& rules = chosen.rules;
    set_rule(bytes, SchemeRule::WORM_ENERGY, rules.worm_energy);
    set_rule(bytes, SchemeRule::ROUND_TIME, rules.round_minutes);
    set_rule(bytes, SchemeRule::TURN_TIME, rules.turn_seconds);
    set_rule(bytes, SchemeRule::WEAPON_CRATES, rules.weapon_crates);
    set_rule(bytes, SchemeRule::HEALTH_CRATES, rules.health_crates);
    set_rule(bytes, SchemeRule::UTILITY_CRATES, rules.utility_crates);
    set_rule(bytes, SchemeRule::HEALTH_CRATE_ENERGY, rules.crate_energy);

    clear_stock(bytes);
    for (const WaRow& row : chosen.wa) {
        set_stock(bytes, row.weapon, row.stock);
    }

    for (const SuperRow& row : chosen.super) {
        set_stock(bytes, row.weapon, row.stock);
    }

    if (match_setup::team_weapons_allowed(bytes)) {
        match_setup::switch_team_weapons(bytes);
    }

    if (match_setup::super_weapons_allowed(bytes) == chosen.super.empty()) {
        match_setup::switch_super_weapons(bytes);
    }

    return bytes;
}

sim::setup::BtChoice bt_scheme_choice(BtScheme scheme) {
    const Scheme& chosen = scheme_of(scheme);
    std::array<sim::BtWeaponRow, sim::BT_WEAPON_COUNT> rows{};
    if (scheme == BtScheme::LUCKY_DIP) {
        rows.fill({.ammo = 0, .delay = 0, .crates = 1});
    }

    for (const BtRow& row : chosen.bt) {
        rows.at(ids::bt_weapon_index(row.weapon)) = {
            .ammo = row.stock.ammo, .delay = row.stock.delay, .crates = row.stock.crates};
    }

    return {.on = true,
            .rows = rows,
            .sudden_death = chosen.sudden_death,
            .crafting = chosen.crafting,
            .vehicles = chosen.vehicles};
}

}  // namespace wh::game
