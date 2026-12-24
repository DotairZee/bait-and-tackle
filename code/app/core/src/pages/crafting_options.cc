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
constexpr std::array<std::string_view, 4> OPTION_IDS{"crafting", "crafting-pace", "starting-parts", "part-crates"};

void step(sim::PartSupply& supply) {
    const auto next = (static_cast<std::size_t>(std::to_underlying(supply)) + 1) % sim::PART_SUPPLIES;
    supply = static_cast<sim::PartSupply>(next);
}

}  // namespace

std::string_view part_supply_name(sim::PartSupply supply) {
    return SUPPLY_NAMES.at(static_cast<std::size_t>(std::to_underlying(supply)));
}

std::string_view crafting_pace_name(sim::CraftingPace pace) {
    return pace == sim::CraftingPace::SAME_TURN ? "Same turn" : "Wait a turn";
}

rmlui::PageValues crafting_option_values(const sim::CraftingSetup& crafting) {
    return {{"crafting", std::string(crafting.on ? "On" : "Off")},
            {"crafting_on", crafting.on},
            {"crafting_pace", std::string(crafting_pace_name(crafting.pace))},
            {"crafting_waits", crafting.pace == sim::CraftingPace::WAIT_A_TURN},
            {"starting_parts", std::string(part_supply_name(crafting.starting_parts))},
            {"part_crates", std::string(part_supply_name(crafting.part_crates))}};
}

bool change_crafting(sim::CraftingSetup& crafting, std::string_view action) {
    if (action == CRAFTING_ACTION) {
        crafting.on = !crafting.on;
        return true;
    }

    if (action == CRAFTING_PACE_ACTION) {
        crafting.pace = crafting.pace == sim::CraftingPace::SAME_TURN ? sim::CraftingPace::WAIT_A_TURN
                                                                      : sim::CraftingPace::SAME_TURN;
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
