// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/crafting_options.hh>

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/crafting.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace wh::app {

namespace {

constexpr std::array<std::string_view, sim::PART_SUPPLIES> SUPPLY_NAMES{"None", "Few", "Some", "Lots"};
constexpr std::array<std::string_view, 3> OPTION_IDS{"crafting", "starting-parts", "part-crates"};

void step(sim::PartSupply& supply) {
    const auto next = (static_cast<std::size_t>(std::to_underlying(supply)) + 1) % sim::PART_SUPPLIES;
    supply = static_cast<sim::PartSupply>(next);
}

}  // namespace

std::string_view part_supply_name(sim::PartSupply supply) {
    return SUPPLY_NAMES.at(static_cast<std::size_t>(std::to_underlying(supply)));
}

rmlui::PageValues crafting_option_values(const sim::CraftingSetup& crafting) {
    return {{"crafting", std::string(crafting.on ? "On" : "Off")},
            {"crafting_on", crafting.on},
            {"starting_parts", std::string(part_supply_name(crafting.starting_parts))},
            {"part_crates", std::string(part_supply_name(crafting.part_crates))}};
}

bool change_crafting(sim::CraftingSetup& crafting, std::string_view action) {
    if (action == CRAFTING_ACTION) {
        crafting.on = !crafting.on;
        return true;
    }

    if (action == STARTING_PARTS_ACTION) {
        step(crafting.starting_parts);
        return true;
    }

    if (action == PART_CRATES_ACTION) {
        step(crafting.part_crates);
        return true;
    }

    return false;
}

bool is_crafting_option(std::string_view id) { return std::ranges::contains(OPTION_IDS, id); }

}  // namespace wh::app
