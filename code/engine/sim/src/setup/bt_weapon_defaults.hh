// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's kinds' built-in definitions (bt_weapon_defaults.cc). Each
// one from another classic game is the WA weapon it grew from, changed the
// way that game changed it.
#pragma once

#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/weapon_def.hh>

#include <array>

namespace wh::sim::setup::weapon_defaults {

// Every Bait & Tackle kind's built-in definition, made from WA's built-in
// table (fill_defaults) before the scheme's settings are laid over it. Each
// kind's weight among a crate's weapons is its row's crates as WA reads a
// weapon's Crates byte: times 20, as a byte; a crate holds one of it.
void fill_bt_defaults(std::array<WeaponDef, BT_WEAPON_COUNT>& weapons, const std::array<WeaponDef, WEAPON_COUNT>& wa,
                      const std::array<BtWeaponRow, BT_WEAPON_COUNT>& rows);

}  // namespace wh::sim::setup::weapon_defaults
