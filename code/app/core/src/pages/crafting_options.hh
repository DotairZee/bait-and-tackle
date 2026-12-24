// SPDX-License-Identifier: GPL-3.0-or-later
// The four switches of the scheme's weapons page that say whether a match
// has crafting, whether what a bench makes waits a turn, and how many parts
// the match gives.
#pragma once

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/crafting.hh>

#include <string_view>

namespace wh::app {

// What the switches ask for: crafting turned on or off for the match, its
// pace turned to the other, and
// the parts each team starts with and the crates of parts stepped to the next
// amount, going round. They are no byte of the scheme.
inline constexpr std::string_view CRAFTING_ACTION = "match:crafting";
inline constexpr std::string_view CRAFTING_PACE_ACTION = "match:crafting-pace";
inline constexpr std::string_view STARTING_PARTS_ACTION = "match:starting-parts";
inline constexpr std::string_view PART_CRATES_ACTION = "match:part-crates";

// An amount of parts as the switches name it: "None", "Few", "Some", "Lots".
[[nodiscard]] std::string_view part_supply_name(sim::PartSupply supply);

// A pace as its switch names it: "Wait a turn" or "Same turn".
[[nodiscard]] std::string_view crafting_pace_name(sim::CraftingPace pace);

// The switches' values: `crafting`, "On" or "Off", `crafting_on`, which shows
// the other three, `crafting_pace`, `crafting_waits` while that is a turn's
// wait, `starting_parts` and `part_crates`.
[[nodiscard]] rmlui::PageValues crafting_option_values(const sim::CraftingSetup& crafting);

// The setup after `action`: whether it was one of the four.
bool change_crafting(sim::CraftingSetup& crafting, std::string_view action);

// Whether `id` is one of the switches' ("crafting", "crafting-pace",
// "starting-parts", "part-crates").
[[nodiscard]] bool is_crafting_option(std::string_view id);

}  // namespace wh::app
