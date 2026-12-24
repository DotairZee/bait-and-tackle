// SPDX-License-Identifier: GPL-3.0-or-later
// What a ready-made scheme gives its weapons, written to the bytes of WA's
// scheme format.
#pragma once

#include <wh/assets/game_files/scheme.hh>
#include <wh/match_setup/scheme_rules.hh>

#include <cstdint>

namespace wh::game {

// A weapon's stock (match_setup::INFINITE_AMMO is infinite), its delay in
// turns and its crate weight, 0 to 5, as WA's bars have them.
struct Stock {
    std::uint8_t ammo = 0;
    std::uint8_t delay = 0;
    std::uint8_t crates = 0;
};

// The weapon's stock, delay and crates, at 100 % power.
void set_stock(match_setup::SchemeBytes body, assets::SchemeWeapon weapon, const Stock& stock);
void set_stock(match_setup::SchemeBytes body, assets::SchemeSuperWeapon weapon, const Stock& stock);

// No weapon of the weapon window and no super weapon in stock or in crates,
// each at 100 % power.
void clear_stock(match_setup::SchemeBytes body);

// The rule's byte.
void set_rule(match_setup::SchemeBytes body, match_setup::SchemeRule rule, std::uint8_t value);

}  // namespace wh::game
