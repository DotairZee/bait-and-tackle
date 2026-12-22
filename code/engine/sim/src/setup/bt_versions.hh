// SPDX-License-Identifier: GPL-3.0-or-later
// Weapons as another game had them, for a Bait & Tackle match that chose
// so (BtSetup::versions).
#pragma once

#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/match_setup.hh>
#include <wh/sim/state/weapon_def.hh>

#include <array>

namespace wh::sim::setup::weapon_defaults {

// Turns each weapon that plays in its other version into that, once the
// scheme's parameters have set WA's: its damage keeps the scheme's power, in
// proportion.
void apply_versions(MatchSetup& setup);
// How often the weapons of COUNTED_WEAPONS fire, where `counts` says: the shots
// a turn allows, and a gun's bullets.
void apply_counts(std::array<WeaponDef, WEAPON_COUNT>& weapons, const BtCounts& counts);

}  // namespace wh::sim::setup::weapon_defaults
