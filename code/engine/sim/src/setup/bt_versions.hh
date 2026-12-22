// SPDX-License-Identifier: GPL-3.0-or-later
// WA's weapons as another game had them, for a Bait & Tackle match that chose
// so (BtSetup::versions).
#pragma once

#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/weapon_def.hh>

#include <array>

namespace wh::sim::setup::weapon_defaults {

// Turns each weapon whose version is Worms 2's into Worms 2's, once the
// scheme's parameters have set WA's: its damage keeps the scheme's power, in
// proportion.
void apply_versions(std::array<WeaponDef, WEAPON_COUNT>& weapons, const BtVersions& versions);
// How often the weapons of COUNTED_WEAPONS fire, where `counts` says: the shots
// a turn allows, and a gun's bullets.
void apply_counts(std::array<WeaponDef, WEAPON_COUNT>& weapons, const BtCounts& counts);

}  // namespace wh::sim::setup::weapon_defaults
