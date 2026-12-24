// SPDX-License-Identifier: GPL-3.0-or-later
// What the weapon panel's crafting tab says of the weapon chosen and of the
// bench.
#pragma once

#include <wh/ids/weapon.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>

#include <string>
#include <string_view>

namespace wh::game {

// What a crafted kind does that the weapon it is made after doesn't; empty for
// any other.
[[nodiscard]] std::string_view crafted_about(ids::Weapon kind);

// Why the bench doesn't make one, and why it doesn't take one apart; empty
// where the bench's line says it, or it does.
[[nodiscard]] std::string_view craft_note(sim::CraftRefusal refusal);
[[nodiscard]] std::string_view dismantle_note(sim::CraftRefusal refusal);

// How the bench stands: `making` what is on it by name, and `waiting` with an
// order on its way to it.
[[nodiscard]] std::string bench_status(sim::CraftingPace pace, const sim::CraftingBench& bench, std::string_view making,
                                       bool waiting);

}  // namespace wh::game
