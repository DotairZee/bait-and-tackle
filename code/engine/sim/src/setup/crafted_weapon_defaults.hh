// SPDX-License-Identifier: GPL-3.0-or-later
// The crafted kinds' built-in definitions (ids::crafted_weapon).
#pragma once

#include <wh/sim/state/bt_match.hh>

#include <array>

namespace wh::sim::setup::weapon_defaults {

// Has a Holy Grenade's blast throw out three of the match's mines: what the
// crafted kind and W.M.D's version of the Holy Grenade both do.
void holy_mine_grenade(WeaponDef& weapon);

// Fills the crafted kinds in `weapons` (by ids::bt_weapon_index) from the
// built-in definitions of the WA weapons they are made after. None is ever in
// a crate.
void fill_crafted_defaults(std::array<WeaponDef, BT_KIND_COUNT>& weapons,
                           const std::array<WeaponDef, WEAPON_COUNT>& wa);

}  // namespace wh::sim::setup::weapon_defaults
