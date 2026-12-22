// SPDX-License-Identifier: GPL-3.0-or-later
// The three switches of the scheme's weapons page that say whether a match
// has crafting, and how many parts it gives.
#pragma once

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/crafting.hh>

#include <string_view>

namespace wh::app {

// What the switches ask for: crafting turned on or off for the match, and
// the parts each team starts with and the crates of parts stepped to the next
// amount, going round. They are no byte of the scheme.
inline constexpr std::string_view CRAFTING_ACTION = "match:crafting";
inline constexpr std::string_view STARTING_PARTS_ACTION = "match:starting-parts";
inline constexpr std::string_view PART_CRATES_ACTION = "match:part-crates";

// An amount of parts as the switches name it: "None", "Few", "Some", "Lots".
[[nodiscard]] std::string_view part_supply_name(sim::PartSupply supply);

// The switches' values: `crafting`, "On" or "Off", `crafting_on`, which shows
// the other two, `starting_parts` and `part_crates`.
[[nodiscard]] rmlui::PageValues crafting_option_values(const sim::CraftingSetup& crafting);

// The setup after `action`: whether it was one of the three.
bool change_crafting(sim::CraftingSetup& crafting, std::string_view action);

// Whether `id` is one of the switches' ("crafting", "starting-parts",
// "part-crates").
[[nodiscard]] bool is_crafting_option(std::string_view id);

}  // namespace wh::app
