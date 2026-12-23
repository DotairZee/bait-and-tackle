// SPDX-License-Identifier: GPL-3.0-or-later
// The weapons of the vehicles and mounted guns (ids::mounted_weapon), as
// definitions their shots are launched from.
#pragma once

#include <wh/sim/state/bt_match.hh>

#include <array>

namespace wh::sim::setup::weapon_defaults {

// Fills the mounted kinds in `weapons` (by ids::bt_weapon_index) from the
// built-in definitions of the WA weapons that fire as they do. No team has
// one in its panel, and none is ever in a crate.
void fill_mounted_defaults(std::array<WeaponDef, BT_KIND_COUNT>& weapons,
                           const std::array<WeaponDef, WEAPON_COUNT>& wa);

}  // namespace wh::sim::setup::weapon_defaults
