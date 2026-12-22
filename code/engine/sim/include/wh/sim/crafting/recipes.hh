// SPDX-License-Identifier: GPL-3.0-or-later
// What each weapon and utility is made from and what it breaks down to. The
// figures are Worms W.M.D's for each it shares with WA or Bait & Tackle, and
// those of the nearest weapon in strength and rarity for the rest.
#pragma once

#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/weapon_def.hh>

#include <optional>

namespace wh::sim {

// The parts `weapon` is made from; none for what is never made (Skip Go and
// Surrender, which every team always has).
[[nodiscard]] std::optional<PartCounts> recipe_of(Weapon weapon);

// The parts one of `weapon` breaks down to: its recipe without its rarest
// part, which is lost. None for what has no recipe.
[[nodiscard]] std::optional<PartCounts> parts_from(Weapon weapon);

// The parts each alliance starts with.
[[nodiscard]] PartCounts starting_parts(PartSupply supply);

}  // namespace wh::sim
