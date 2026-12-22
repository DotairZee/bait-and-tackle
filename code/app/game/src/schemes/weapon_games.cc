// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/schemes/weapon_games.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/sim/state/bt_match.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace wh::game {

namespace {

using ids::Weapon;

// The bytes of a weapon: its ammo, power, delay and crates.
constexpr std::size_t WEAPON_SIZE = 4;

constexpr std::array<std::string_view, WORMS_GAME_COUNT> NAMES{
    "Worms (1995)",     "Worms: Director's Cut", "Worms 2",
    "Worms Armageddon", "Worms World Party",     "Open Warfare 2",
    "Worms Reloaded",   "Battle Islands",        "Worms Revolution",
    "Worms 3",          "Worms Clan Wars",       "Worms 4",
    "Worms W.M.D",
};

using WeaponSet = std::array<bool, ids::WEAPON_COUNT + ids::BT_WEAPON_COUNT>;

constexpr WeaponSet set_of(std::initializer_list<Weapon> weapons) {
    WeaponSet set{};
    for (const Weapon weapon : weapons) {
        set.at(static_cast<std::size_t>(std::to_underlying(weapon))) = true;
    }

    return set;
}

constexpr WeaponSet with(WeaponSet set, std::initializer_list<Weapon> weapons) {
    for (const Weapon weapon : weapons) {
        set.at(static_cast<std::size_t>(std::to_underlying(weapon))) = true;
    }

    return set;
}

// With the Banana Bomb, Minigun and Sheep, which it had in crates alone, and
// the Mole Bomb of its Reinforcements, a grenade that has only its name in
// common with WA's.
constexpr WeaponSet WORMS_SET = set_of({
    Weapon::BAZOOKA,      Weapon::HOMING_MISSILE,
    Weapon::GRENADE,      Weapon::CLUSTER_BOMB,
    Weapon::BANANA_BOMB,  Weapon::SHOTGUN,
    Weapon::UZI,          Weapon::MINIGUN,
    Weapon::FIRE_PUNCH,   Weapon::DRAGON_BALL,
    Weapon::KAMIKAZE,     Weapon::PROD,
    Weapon::DYNAMITE,     Weapon::MINE,
    Weapon::SHEEP,        Weapon::AIR_STRIKE,
    Weapon::BLOW_TORCH,   Weapon::GIRDER,
    Weapon::NINJA_ROPE,   Weapon::BUNGEE,
    Weapon::TELEPORT,     Weapon::PNEUMATIC_DRILL,
    Weapon::MOLE_GRENADE,
});

// Its Grenade Launcher is the Mortar of the later games.
constexpr WeaponSet DIRECTORS_CUT_SET = set_of({
    Weapon::BAZOOKA,         Weapon::HOMING_MISSILE, Weapon::GRENADE,       Weapon::CLUSTER_BOMB,
    Weapon::MORTAR,          Weapon::SHOTGUN,        Weapon::UZI,           Weapon::HANDGUN,
    Weapon::FIRE_PUNCH,      Weapon::DRAGON_BALL,    Weapon::DYNAMITE,      Weapon::SHEEP,
    Weapon::AIR_STRIKE,      Weapon::PETROL_BOMB,    Weapon::TELEPORT,      Weapon::BLOW_TORCH,
    Weapon::PNEUMATIC_DRILL, Weapon::MINE,           Weapon::NINJA_ROPE,    Weapon::BUNGEE,
    Weapon::GIRDER,          Weapon::KAMIKAZE,       Weapon::HOMING_PIGEON, Weapon::MAD_COW,
    Weapon::BANANA_BOMB,     Weapon::HOLY_GRENADE,   Weapon::MINIGUN,       Weapon::BASEBALL_BAT,
    Weapon::SUPER_SHEEP,     Weapon::SHEEP_STRIKE,   Weapon::OLD_WOMAN,     Weapon::MING_VASE,
    Weapon::POSTAL_STRIKE,   Weapon::NUCLEAR_BOMB,   Weapon::DONKEY,        Weapon::SHEEP_ON_A_ROPE,
});

constexpr WeaponSet WORMS2_SET = with(DIRECTORS_CUT_SET, {
                                                             Weapon::PROD,
                                                             Weapon::NAPALM_STRIKE,
                                                             Weapon::PARACHUTE,
                                                             Weapon::SUPER_BANANA,
                                                             Weapon::SALLY_ARMY,
                                                             Weapon::MB_BOMB,
                                                             Weapon::CARPET_BOMB,
                                                             Weapon::MAGIC_BULLET,
                                                             Weapon::CRATESPY,
                                                             Weapon::HOMING_CLUSTER_BOMB,
                                                             Weapon::HOMING_AIR_STRIKE,
                                                             Weapon::CLONED_SHEEP,
                                                         });

// Every weapon of WA's own.
constexpr WeaponSet armageddon_set() {
    WeaponSet set{};
    std::ranges::fill_n(set.begin(), ids::WEAPON_COUNT, true);
    return set;
}

// Armageddon's, with the three its Game Boy Advance version added.
constexpr WeaponSet world_party_set() {
    return with(armageddon_set(), {Weapon::HOMING_CLUSTER_BOMB, Weapon::HOMING_AIR_STRIKE, Weapon::CHAINSAW});
}

constexpr WeaponSet OPEN_WARFARE2_SET = set_of({
    Weapon::BAZOOKA,
    Weapon::HOMING_MISSILE,
    Weapon::GRENADE,
    Weapon::CLUSTER_BOMB,
    Weapon::BANANA_BOMB,
    Weapon::DYNAMITE,
    Weapon::AIR_STRIKE,
    Weapon::SHOTGUN,
    Weapon::UZI,
    Weapon::FIRE_PUNCH,
    Weapon::DRAGON_BALL,
    Weapon::PROD,
    Weapon::MINE,
    Weapon::SHEEP,
    Weapon::KAMIKAZE,
    Weapon::DONKEY,
    Weapon::HOLY_GRENADE,
    Weapon::SUPER_SHEEP,
    Weapon::BLOW_TORCH,
    Weapon::NINJA_ROPE,
    Weapon::GIRDER,
    Weapon::JET_PACK,
    Weapon::TELEPORT,
    Weapon::PNEUMATIC_DRILL,
    Weapon::PARACHUTE,
    Weapon::BUNKER_BUSTER,
    Weapon::SENTRY_GUN,
    Weapon::BOOMERANG,
    Weapon::BUFFALO_OF_LIES,
    Weapon::ELECTROMAGNET,
    Weapon::LIGHTNING_STRIKE,
});

// Worms 2: Armageddon with its Battle Pack, and the two weapons Reloaded's
// patch brought back.
constexpr WeaponSet RELOADED_SET = set_of({
    Weapon::AIR_STRIKE,      Weapon::ARMAGEDDON,
    Weapon::BANANA_BOMB,     Weapon::BASEBALL_BAT,
    Weapon::BAZOOKA,         Weapon::CLUSTER_BOMB,
    Weapon::DONKEY,          Weapon::DRAGON_BALL,
    Weapon::DYNAMITE,        Weapon::EARTH_QUAKE,
    Weapon::FIRE_PUNCH,      Weapon::GRENADE,
    Weapon::HOLY_GRENADE,    Weapon::HOMING_MISSILE,
    Weapon::KAMIKAZE,        Weapon::MINE,
    Weapon::NAPALM_STRIKE,   Weapon::PETROL_BOMB,
    Weapon::SHEEP,           Weapon::SHOTGUN,
    Weapon::SUPER_SHEEP,     Weapon::UZI,
    Weapon::BLOW_TORCH,      Weapon::JET_PACK,
    Weapon::NINJA_ROPE,      Weapon::PARACHUTE,
    Weapon::PNEUMATIC_DRILL, Weapon::PROD,
    Weapon::TELEPORT,        Weapon::GIRDER,
    Weapon::BRIDGEKIT,       Weapon::INVISIBILITY,
    Weapon::LONGBOW,         Weapon::OLD_WOMAN,
    Weapon::BUFFALO_OF_LIES, Weapon::BUNKER_BUSTER,
    Weapon::SENTRY_GUN,      Weapon::LIGHTNING_STRIKE,
    Weapon::GAS_PUMP,        Weapon::POISON_STRIKE,
    Weapon::ELECTROMAGNET,   Weapon::EMERGENCY_TELEPORT,
    Weapon::FERRETS,         Weapon::SUPER_BUNKER_BUSTER,
    Weapon::TERMITES,        Weapon::MARKED_FOR_DEATH,
    Weapon::STEAL,           Weapon::WORSHIP,
});

// Its Team Weapon, which a player builds, is left out.
constexpr WeaponSet BATTLE_ISLANDS_SET = set_of({
    Weapon::BAZOOKA,
    Weapon::GRENADE,
    Weapon::CLUSTER_BOMB,
    Weapon::PETROL_BOMB,
    Weapon::HOMING_MISSILE,
    Weapon::BOOMERANG,
    Weapon::BANANA_BOMB,
    Weapon::HOLY_GRENADE,
    Weapon::SHOTGUN,
    Weapon::UZI,
    Weapon::MINE,
    Weapon::DYNAMITE,
    Weapon::AIR_STRIKE,
    Weapon::NAPALM_STRIKE,
    Weapon::FIRE_PUNCH,
    Weapon::DRAGON_BALL,
    Weapon::PROD,
    Weapon::BASEBALL_BAT,
    Weapon::SHEEP,
    Weapon::SUPER_SHEEP,
    Weapon::BUFFALO_OF_LIES,
    Weapon::DONKEY,
    Weapon::ARMAGEDDON,
    Weapon::KAMIKAZE,
    Weapon::BLOW_TORCH,
    Weapon::PNEUMATIC_DRILL,
    Weapon::BUNKER_BUSTER,
    Weapon::GIRDER,
    Weapon::JET_PACK,
    Weapon::NINJA_ROPE,
    Weapon::TELEPORT,
    Weapon::PARACHUTE,
    Weapon::ELECTROMAGNET,
    Weapon::SENTRY_GUN,
    Weapon::LIGHTNING_STRIKE,
    Weapon::FLARE,
    Weapon::EMP_GRENADE,
});

// With its Funfair and Mars packs. Its Stick Up is Reloaded's Steal.
constexpr WeaponSet REVOLUTION_SET = set_of({
    Weapon::AIR_STRIKE,
    Weapon::BANANA_BOMB,
    Weapon::BASEBALL_BAT,
    Weapon::BAZOOKA,
    Weapon::BUNKER_BUSTER,
    Weapon::CLUSTER_BOMB,
    Weapon::DONKEY,
    Weapon::DRAGON_BALL,
    Weapon::DYNAMITE,
    Weapon::FIRE_PUNCH,
    Weapon::FLAME_THROWER,
    Weapon::GRENADE,
    Weapon::HOLY_GRENADE,
    Weapon::HOMING_MISSILE,
    Weapon::KAMIKAZE,
    Weapon::MINE,
    Weapon::OLD_WOMAN,
    Weapon::PETROL_BOMB,
    Weapon::PROD,
    Weapon::SENTRY_GUN,
    Weapon::SHEEP,
    Weapon::SHOTGUN,
    Weapon::SUPER_SHEEP,
    Weapon::UZI,
    Weapon::MOLE_BOMB,
    Weapon::JET_PACK,
    Weapon::BLOW_TORCH,
    Weapon::NINJA_ROPE,
    Weapon::PNEUMATIC_DRILL,
    Weapon::PARACHUTE,
    Weapon::GIRDER,
    Weapon::ELECTROMAGNET,
    Weapon::SELECT_WORM,
    Weapon::TELEPORT,
    Weapon::STEAL,
    Weapon::ARMAGEDDON,
    Weapon::SKUNK,
    Weapon::NAPALM_STRIKE,
    Weapon::BUFFALO_OF_LIES,
    Weapon::GAS_PUMP,
    Weapon::LIGHTNING_STRIKE,
    Weapon::BOGGY_B,
    Weapon::TELESWAP,
    Weapon::TELESHIELD,
    Weapon::KNOCK_OUT,
    Weapon::CRATE_STRIKE,
});

// No list of all its weapons is to be had. These are Revolution's, but for
// the ones it is known to have dropped, and the ones it is known to have
// added.
constexpr WeaponSet worms3_set() {
    WeaponSet set = with(REVOLUTION_SET, {Weapon::BLACK_HOLE_GRENADE, Weapon::BOOMERANG, Weapon::HOMING_PIGEON,
                                          Weapon::NORAS_VIRUS, Weapon::CANNED_HEAT});
    for (const Weapon weapon : {Weapon::MOLE_BOMB, Weapon::FLAME_THROWER, Weapon::STEAL}) {
        set.at(static_cast<std::size_t>(std::to_underlying(weapon))) = false;
    }

    return set;
}

// All of Revolution's that a match here has, and what it added to them.
constexpr WeaponSet CLAN_WARS_SET = with(REVOLUTION_SET, {
                                                             Weapon::MEGA_MORTAR,
                                                             Weapon::WHOOPSIE_CUSHION,
                                                             Weapon::WINGED_MONKEY,
                                                             Weapon::BOVINE_BLITZ,
                                                             Weapon::TELEPORT_GUN,
                                                             Weapon::EQUALISER,
                                                             Weapon::GRAVEDIGGER,
                                                             Weapon::WORM_CHARM,
                                                         });

// With what came at Christmas and after.
constexpr WeaponSet WORMS4_SET = set_of({
    Weapon::BAZOOKA,
    Weapon::HOMING_MISSILE,
    Weapon::GRENADE,
    Weapon::CLUSTER_BOMB,
    Weapon::BANANA_BOMB,
    Weapon::PETROL_BOMB,
    Weapon::HOLY_GRENADE,
    Weapon::DYNAMITE,
    Weapon::MINE,
    Weapon::SHEEP,
    Weapon::SUPER_SHEEP,
    Weapon::OLD_WOMAN,
    Weapon::BUFFALO_OF_LIES,
    Weapon::FIRE_PUNCH,
    Weapon::KAMIKAZE,
    Weapon::PROD,
    Weapon::BASEBALL_BAT,
    Weapon::SHOTGUN,
    Weapon::UZI,
    Weapon::FLAME_THROWER,
    Weapon::SENTRY_GUN,
    Weapon::AIR_STRIKE,
    Weapon::DONKEY,
    Weapon::BUNKER_BUSTER,
    Weapon::BOGGY_B,
    Weapon::ARMAGEDDON,
    Weapon::BLACK_HOLE_GRENADE,
    Weapon::HAILEYS_COMET,
    Weapon::DICE_BOMB,
    Weapon::CRACKER_JACK,
    Weapon::VOODOO_DOLL,
    Weapon::TELEPORT,
    Weapon::BLOW_TORCH,
    Weapon::NINJA_ROPE,
    Weapon::GIRDER,
    Weapon::PARACHUTE,
    Weapon::JET_PACK,
});

// With the weapons it had only by crafting them.
constexpr WeaponSet WMD_SET = set_of({
    Weapon::BAZOOKA,       Weapon::SHEEP_LAUNCHER,  Weapon::GRENADE,       Weapon::CLUSTER_BOMB,
    Weapon::BANANA_BOMB,   Weapon::SUPER_BANANA,    Weapon::HOLY_GRENADE,  Weapon::SHOTGUN,
    Weapon::UZI,           Weapon::MINIGUN,         Weapon::FIRE_PUNCH,    Weapon::BASEBALL_BAT,
    Weapon::PROD,          Weapon::DYNAMITE,        Weapon::MING_VASE,     Weapon::MINE,
    Weapon::SHEEP,         Weapon::SUPER_SHEEP,     Weapon::OLD_WOMAN,     Weapon::AIR_STRIKE,
    Weapon::MINE_STRIKE,   Weapon::HOMING_MISSILE,  Weapon::DONKEY,        Weapon::ARMAGEDDON,
    Weapon::CARPET_BOMB,   Weapon::KAMIKAZE,        Weapon::JET_PACK,      Weapon::PARACHUTE,
    Weapon::GIRDER,        Weapon::NINJA_ROPE,      Weapon::BLOW_TORCH,    Weapon::TELEPORT,
    Weapon::SELECT_WORM,   Weapon::STICKY_GRENADE,  Weapon::GAS_GRENADE,   Weapon::SENTRY_GUN,
    Weapon::BUNKER_BUSTER, Weapon::ELECTROMAGNET,   Weapon::PHONE_BATTERY, Weapon::UNWANTED_PRESENT,
    Weapon::OMG_STRIKE,    Weapon::SHEEP_ON_A_ROPE, Weapon::DRONE,         Weapon::TASTY_WORM_LICK,
    Weapon::WORM_STINGER,  Weapon::W1_ROCKET,
});

constexpr std::array<WeaponSet, WORMS_GAME_COUNT> SETS{
    WORMS_SET,    DIRECTORS_CUT_SET,  WORMS2_SET,     armageddon_set(), world_party_set(), OPEN_WARFARE2_SET,
    RELOADED_SET, BATTLE_ISLANDS_SET, REVOLUTION_SET, worms3_set(),     CLAN_WARS_SET,     WORMS4_SET,
    WMD_SET,
};

// Every weapon but NONE is some game's, so with every game chosen each scheme
// stays as it is.
consteval bool every_weapon_has_a_game() {
    for (std::size_t weapon = 1; weapon < WeaponSet{}.size(); ++weapon) {
        if (std::ranges::none_of(SETS, [weapon](const WeaponSet& set) { return set.at(weapon); })) {
            return false;
        }
    }

    return true;
}

static_assert(every_weapon_has_a_game());

}  // namespace

std::string_view worms_game_name(WormsGame game) { return NAMES.at(std::to_underlying(game)); }

bool had_weapon(WormsGame game, ids::Weapon weapon) {
    return weapon == Weapon::SKIP_GO || weapon == Weapon::SURRENDER ||
           SETS.at(std::to_underlying(game)).at(static_cast<std::size_t>(std::to_underlying(weapon)));
}

std::size_t bt_weapons_of(WormsGame game) {
    const WeaponSet& set = SETS.at(std::to_underlying(game));
    return static_cast<std::size_t>(std::ranges::count(set.begin() + ids::WEAPON_COUNT, set.end(), true));
}

WeaponGames::WeaponGames() { chosen_.fill(true); }

bool WeaponGames::chosen(WormsGame game) const { return chosen_.at(std::to_underlying(game)); }

bool WeaponGames::every() const {
    return std::ranges::all_of(chosen_, [](bool chosen) { return chosen; });
}

bool WeaponGames::has(ids::Weapon weapon) const {
    for (std::size_t index = 0; index < WORMS_GAME_COUNT; ++index) {
        if (chosen_.at(index) && had_weapon(static_cast<WormsGame>(index), weapon)) {
            return true;
        }
    }

    return false;
}

bool WeaponGames::turn(WormsGame game) {
    bool& chosen = chosen_.at(std::to_underlying(game));
    if (chosen && std::ranges::count(chosen_, true) == 1) {
        return false;
    }

    chosen = !chosen;
    return true;
}

void WeaponGames::turn_only(WormsGame game) {
    const bool only = chosen(game) && std::ranges::count(chosen_, true) == 1;
    chosen_.fill(only);
    chosen_.at(std::to_underlying(game)) = true;
}

MatchScheme scheme_of_games(const MatchScheme& scheme, const WeaponGames& games) {
    std::array<std::uint8_t, MATCH_SCHEME_SIZE> bytes{};
    std::ranges::copy(scheme.bytes(), bytes.begin());

    const auto take = [&bytes](std::size_t first, std::size_t weapon) {
        const std::size_t at = first + (WEAPON_SIZE * weapon);
        bytes.at(at + std::to_underlying(match_setup::WeaponValue::AMMO)) = 0;
        bytes.at(at + std::to_underlying(match_setup::WeaponValue::CRATES)) = 0;
    };
    for (std::size_t weapon = 0; weapon < assets::SCHEME_WEAPON_COUNT; ++weapon) {
        if (!games.has(assets::weapon_kind(static_cast<assets::SchemeWeapon>(weapon)))) {
            take(assets::SCHEME_WEAPONS_OFFSET, weapon);
        }
    }
    for (std::size_t weapon = 0; weapon < assets::SCHEME_SUPER_WEAPON_COUNT; ++weapon) {
        if (!games.has(assets::weapon_kind(static_cast<assets::SchemeSuperWeapon>(weapon)))) {
            take(assets::SCHEME_SUPER_WEAPONS_OFFSET, weapon);
        }
    }

    if (!games.chosen(WormsGame::ARMAGEDDON)) {
        bytes.at(match_setup::rule_offset(match_setup::SchemeRule::UTILITY_CRATES)) = 0;
    }

    return std::ranges::equal(bytes, scheme.bytes()) ? scheme : MatchScheme(MatchScheme::CUSTOM, false, bytes);
}

std::array<sim::BtWeaponRow, ids::BT_WEAPON_COUNT> bt_rows_of_games(
    const std::array<sim::BtWeaponRow, ids::BT_WEAPON_COUNT>& rows, const WeaponGames& games) {
    std::array<sim::BtWeaponRow, ids::BT_WEAPON_COUNT> left = rows;
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (!games.has(static_cast<ids::Weapon>(ids::WEAPON_COUNT + index))) {
            left.at(index) = {};
        }
    }

    return left;
}

}  // namespace wh::game
