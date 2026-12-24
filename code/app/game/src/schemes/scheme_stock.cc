// SPDX-License-Identifier: GPL-3.0-or-later
#include "schemes/scheme_stock.hh"

#include <wh/assets/game_files/scheme.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::game {

namespace {

// The bytes of a weapon: its ammo, power, delay and crates.
constexpr std::size_t WEAPON_SIZE = 4;
// A weapon's power 2 is 100 %.
constexpr std::uint8_t FULL_POWER = 2;

void set_weapon(match_setup::SchemeBytes body, std::size_t first, std::size_t weapon, const Stock& stock) {
    const std::size_t at = first + (WEAPON_SIZE * weapon);
    body[at + std::to_underlying(match_setup::WeaponValue::AMMO)] = stock.ammo;
    body[at + std::to_underlying(match_setup::WeaponValue::POWER)] = FULL_POWER;
    body[at + std::to_underlying(match_setup::WeaponValue::DELAY)] = stock.delay;
    body[at + std::to_underlying(match_setup::WeaponValue::CRATES)] = stock.crates;
}

}  // namespace

void set_stock(match_setup::SchemeBytes body, assets::SchemeWeapon weapon, const Stock& stock) {
    set_weapon(body, assets::SCHEME_WEAPONS_OFFSET, std::to_underlying(weapon), stock);
}

void set_stock(match_setup::SchemeBytes body, assets::SchemeSuperWeapon weapon, const Stock& stock) {
    set_weapon(body, assets::SCHEME_SUPER_WEAPONS_OFFSET, std::to_underlying(weapon), stock);
}

void clear_stock(match_setup::SchemeBytes body) {
    for (std::size_t weapon = 0; weapon < match_setup::WINDOW_WEAPON_COUNT; ++weapon) {
        set_weapon(body, assets::SCHEME_WEAPONS_OFFSET, weapon, {});
    }

    for (std::size_t weapon = 0; weapon < assets::SCHEME_SUPER_WEAPON_COUNT; ++weapon) {
        set_weapon(body, assets::SCHEME_SUPER_WEAPONS_OFFSET, weapon, {});
    }
}

void set_rule(match_setup::SchemeBytes body, match_setup::SchemeRule rule, std::uint8_t value) {
    body[match_setup::rule_offset(rule)] = value;
}

}  // namespace wh::game
