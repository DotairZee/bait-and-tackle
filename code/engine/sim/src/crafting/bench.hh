// SPDX-License-Identifier: GPL-3.0-or-later
// The benches as a match plays: what an order does, what a turn's start
// brings, and what a crate of parts holds.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/crafting/craft_order.hh>

#include <cstdint>

namespace wh::sim {

// Each alliance's parts as a round starts.
void lay_out_benches(MatchState& match);

// The order is carried out, unless something stands in its way: what a weapon
// is made of leaves the bench at once and the weapon comes at the alliance's
// next turn, or at once by the match's pace (CraftingPace); a weapon broken
// down goes and its parts come at once.
void take_craft_order(MatchState& match, const CraftOrder& order);

// The team's turn starts: its alliance has what its bench was making, and may
// use the bench again. The weapon it now has; NONE for none.
Weapon open_bench(MatchState& match, std::uint32_t team);

// Whether a crate of parts falls after this turn, drawn from the match's
// generator while crafting is on.
[[nodiscard]] bool part_crate_due(MatchState& match);

// The parts in a crate a team opens, drawn from the match's generator and put
// on its alliance's bench.
PartCounts open_part_crate(MatchState& match, std::uint32_t team);

}  // namespace wh::sim
