// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/schemes/worms2_modes.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace wh::game {

namespace {

using assets::SchemeSuperWeapon;
using assets::SchemeWeapon;

constexpr std::size_t MODE_COUNT = WORMS2_MODES.size();

// The bytes of a weapon: its ammo, power, delay and crates.
constexpr std::size_t WEAPON_SIZE = 4;
// A weapon's power 2 is 100 %.
constexpr std::uint8_t FULL_POWER = 2;
// The mine fuse's byte for a random fuse.
constexpr std::uint8_t RANDOM_FUSE = 4;

constexpr std::array<std::string_view, MODE_COUNT> NAMES{
    "Worms 2: Standard", "Worms 2: Original", "Worms 2: Director's Cut", "Worms 2: United", "Worms 2: Tournament",
};

struct Rules {
    std::uint8_t round_minutes = 0;
    std::uint8_t turn_seconds = 0;
    std::uint8_t mine_fuse = 0;
    bool dud_mines = false;
    std::uint8_t crate_chance = 0;  // percent
};

constexpr std::array<Rules, MODE_COUNT> RULES{{
    {.round_minutes = 10, .turn_seconds = 60, .mine_fuse = RANDOM_FUSE, .dud_mines = true, .crate_chance = 20},
    {.round_minutes = 15, .turn_seconds = 60, .mine_fuse = 0, .dud_mines = false, .crate_chance = 0},
    {.round_minutes = 15, .turn_seconds = 30, .mine_fuse = 0, .dud_mines = false, .crate_chance = 0},
    {.round_minutes = 15, .turn_seconds = 60, .mine_fuse = 3, .dud_mines = true, .crate_chance = 20},
    {.round_minutes = 10, .turn_seconds = 30, .mine_fuse = 0, .dud_mines = false, .crate_chance = 0},
}};

// What a mode gives a weapon: its stock (10 is infinite), its delay in turns
// and its crate weight, as WA's bar has it: Worms 2's 0 to 10 halved, rounded
// up, to WA's 0 to 5.
struct Stock {
    std::uint8_t ammo = 0;
    std::uint8_t delay = 0;
    std::uint8_t crates = 0;
};

template <typename Weapon>
struct Row {
    Weapon weapon;
    std::array<Stock, MODE_COUNT> modes;  // in WORMS2_MODES' order
};

// Worms 2's weapons that have a slot in WA's scheme, each mode's stock, delay
// and crates.
constexpr std::array<Row<SchemeWeapon>, 33> WEAPONS{{
    {SchemeWeapon::BAZOOKA, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::HOMING_MISSILE, {{{2, 0, 0}, {2, 0, 5}, {2, 0, 0}, {2, 4, 5}, {1, 0, 0}}}},
    {SchemeWeapon::GRENADE, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::CLUSTER_BOMB, {{{5, 0, 0}, {5, 0, 5}, {5, 0, 0}, {5, 0, 5}, {5, 0, 0}}}},
    {SchemeWeapon::BANANA_BOMB, {{{0, 0, 5}, {0, 0, 5}, {0, 0, 5}, {0, 0, 5}, {0, 0, 5}}}},
    {SchemeWeapon::HOLY_GRENADE, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeWeapon::PETROL_BOMB, {{{2, 0, 0}, {0, 0, 0}, {1, 0, 0}, {0, 0, 0}, {1, 0, 0}}}},
    {SchemeWeapon::SHOTGUN, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::HANDGUN, {{{10, 0, 0}, {0, 0, 0}, {10, 0, 0}, {0, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::UZI, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::MINIGUN, {{{0, 0, 5}, {0, 0, 5}, {0, 0, 5}, {0, 0, 5}, {0, 0, 5}}}},
    {SchemeWeapon::FIRE_PUNCH, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::DRAGON_BALL, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::KAMIKAZE, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::DYNAMITE, {{{1, 0, 0}, {1, 0, 5}, {1, 0, 0}, {1, 0, 5}, {1, 0, 0}}}},
    {SchemeWeapon::MINE, {{{2, 0, 0}, {2, 0, 0}, {2, 0, 0}, {2, 0, 0}, {0, 0, 0}}}},
    {SchemeWeapon::AIR_STRIKE, {{{1, 4, 0}, {1, 4, 0}, {1, 4, 0}, {1, 8, 0}, {1, 4, 0}}}},
    {SchemeWeapon::NAPALM_STRIKE, {{{1, 4, 5}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeWeapon::GIRDER, {{{3, 0, 0}, {3, 0, 0}, {3, 0, 0}, {3, 0, 0}, {3, 0, 0}}}},
    {SchemeWeapon::PNEUMATIC_DRILL, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {3, 0, 0}}}},
    {SchemeWeapon::BASEBALL_BAT, {{{1, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {1, 0, 5}}}},
    {SchemeWeapon::PROD, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}}}},
    {SchemeWeapon::TELEPORT, {{{2, 0, 0}, {2, 0, 5}, {2, 0, 0}, {2, 4, 5}, {2, 0, 0}}}},
    {SchemeWeapon::NINJA_ROPE, {{{5, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {5, 0, 0}}}},
    {SchemeWeapon::BUNGEE, {{{5, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {5, 0, 0}}}},
    {SchemeWeapon::PARACHUTE, {{{2, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {2, 0, 0}}}},
    {SchemeWeapon::SHEEP, {{{1, 0, 5}, {0, 0, 5}, {1, 0, 5}, {0, 0, 5}, {1, 0, 5}}}},
    {SchemeWeapon::MAD_COW, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeWeapon::OLD_WOMAN, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeWeapon::MORTAR, {{{10, 0, 0}, {0, 0, 0}, {10, 0, 0}, {0, 0, 0}, {5, 0, 0}}}},
    {SchemeWeapon::BLOW_TORCH, {{{10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {10, 0, 0}, {3, 0, 0}}}},
    {SchemeWeapon::HOMING_PIGEON, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeWeapon::SUPER_SHEEP, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {0, 0, 5}}}},
}};

constexpr std::array<Row<SchemeSuperWeapon>, 3> SUPER_WEAPONS{{
    {SchemeSuperWeapon::MING_VASE, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 5}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeSuperWeapon::MAIL_STRIKE, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 3}, {0, 0, 0}, {0, 0, 5}}}},
    {SchemeSuperWeapon::SUPER_BANANA, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 5}}}},
}};

// The two weapons Worms 2 had that WA never did, each mode's stock, delay and
// crates: crate-only in Standard and Tournament.
constexpr std::array<Row<ids::Weapon>, 2> BT_WEAPONS{{
    {ids::Weapon::HOMING_CLUSTER_BOMB, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 5}}}},
    {ids::Weapon::HOMING_AIR_STRIKE, {{{0, 0, 5}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 5}}}},
}};

// How often a mode's weapons fire, in sim::COUNTED_WEAPONS' order: the Cluster
// Bombs, Petrol Bombs and Blow Torches a turn, and the Handgun's and the
// Minigun's bullets. Every other weapon fires as often as in WA.
constexpr std::array<sim::BtCounts, MODE_COUNT> COUNTS{{
    {3, 2, 3, 6, 20},
    {1, 1, 3, 3, 10},
    {3, 2, 3, 3, 20},
    {1, 1, 3, 3, 10},
    {3, 2, 3, 6, 20},
}};

void set_weapon(match_setup::SchemeBytes body, std::size_t first, std::size_t weapon, const Stock& stock) {
    const std::size_t at = first + (WEAPON_SIZE * weapon);
    body[at + std::to_underlying(match_setup::WeaponValue::AMMO)] = stock.ammo;
    body[at + std::to_underlying(match_setup::WeaponValue::POWER)] = FULL_POWER;
    body[at + std::to_underlying(match_setup::WeaponValue::DELAY)] = stock.delay;
    body[at + std::to_underlying(match_setup::WeaponValue::CRATES)] = stock.crates;
}

void set_rule(match_setup::SchemeBytes body, match_setup::SchemeRule rule, std::uint8_t value) {
    body[match_setup::rule_offset(rule)] = value;
}

}  // namespace

std::array<sim::BtWeaponRow, sim::BT_WEAPON_COUNT> worms2_mode_bt_rows(Worms2Mode mode) {
    std::array<sim::BtWeaponRow, sim::BT_WEAPON_COUNT> rows{};
    for (const auto& row : BT_WEAPONS) {
        const Stock& stock = row.modes.at(std::to_underlying(mode));
        rows.at(ids::bt_weapon_index(row.weapon)) = {.ammo = stock.ammo, .delay = stock.delay, .crates = stock.crates};
    }

    return rows;
}

sim::setup::BtChoice worms2_mode_bt_choice(Worms2Mode mode) {
    sim::setup::BtChoice choice{
        .on = true, .rows = worms2_mode_bt_rows(mode), .versions = {}, .counts = COUNTS.at(std::to_underlying(mode))};
    std::ranges::transform(sim::VERSIONED_WEAPONS, choice.versions.begin(), [](const sim::VersionedWeapon& weapon) {
        return weapon.other == sim::WeaponVersion::WORMS2 ? weapon.other : sim::WeaponVersion::ARMAGEDDON;
    });
    return choice;
}

std::string_view worms2_mode_name(Worms2Mode mode) { return NAMES.at(std::to_underlying(mode)); }

std::array<std::uint8_t, assets::SCHEME_BODY_SIZE> worms2_mode_scheme(Worms2Mode mode,
                                                                      match_setup::ConstSchemeBytes intermediate) {
    std::array<std::uint8_t, assets::SCHEME_BODY_SIZE> bytes{};
    std::ranges::copy(intermediate, bytes.begin());
    const std::size_t index = std::to_underlying(mode);

    const Rules& rules = RULES.at(index);
    set_rule(bytes, match_setup::SchemeRule::ROUND_TIME, rules.round_minutes);
    set_rule(bytes, match_setup::SchemeRule::TURN_TIME, rules.turn_seconds);
    set_rule(bytes, match_setup::SchemeRule::MINE_FUSE, rules.mine_fuse);
    set_rule(bytes, match_setup::SchemeRule::DUD_MINES, rules.dud_mines ? 1 : 0);
    set_rule(bytes, match_setup::SchemeRule::WEAPON_CRATES, rules.crate_chance);
    // A mode with no crates drops none of any kind; one with crates keeps
    // Intermediate's health and utility crates.
    if (rules.crate_chance == 0) {
        set_rule(bytes, match_setup::SchemeRule::HEALTH_CRATES, 0);
        set_rule(bytes, match_setup::SchemeRule::UTILITY_CRATES, 0);
    }

    // Every weapon of the window and every super weapon reads 0 but the ones
    // the mode has.
    for (std::size_t weapon = 0; weapon < match_setup::WINDOW_WEAPON_COUNT; ++weapon) {
        set_weapon(bytes, assets::SCHEME_WEAPONS_OFFSET, weapon, {});
    }
    for (std::size_t weapon = 0; weapon < assets::SCHEME_SUPER_WEAPON_COUNT; ++weapon) {
        set_weapon(bytes, assets::SCHEME_SUPER_WEAPONS_OFFSET, weapon, {});
    }
    // Worms 2 has none of the utilities after the window's weapons, from the
    // Jet Pack on: none in stock and none in crates. Their power bytes stay
    // as they are (the Jet Pack's is its fuel).
    for (std::size_t weapon = match_setup::WINDOW_WEAPON_COUNT; weapon < assets::SCHEME_WEAPON_COUNT; ++weapon) {
        const std::size_t at = assets::SCHEME_WEAPONS_OFFSET + (WEAPON_SIZE * weapon);
        bytes[at + std::to_underlying(match_setup::WeaponValue::AMMO)] = 0;
        bytes[at + std::to_underlying(match_setup::WeaponValue::DELAY)] = 0;
        bytes[at + std::to_underlying(match_setup::WeaponValue::CRATES)] = 0;
    }

    for (const auto& row : WEAPONS) {
        set_weapon(bytes, assets::SCHEME_WEAPONS_OFFSET, std::to_underlying(row.weapon), row.modes.at(index));
    }

    bool super = false;
    for (const auto& row : SUPER_WEAPONS) {
        const Stock& stock = row.modes.at(index);
        set_weapon(bytes, assets::SCHEME_SUPER_WEAPONS_OFFSET, std::to_underlying(row.weapon), stock);
        super = super || stock.ammo > 0 || stock.crates > 0;
    }

    if (super && !match_setup::super_weapons_allowed(bytes)) {
        match_setup::switch_super_weapons(bytes);
    }

    return bytes;
}

}  // namespace wh::game
