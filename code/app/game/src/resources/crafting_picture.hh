// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel's crafting tab as the match has it: what its picture draws.
#pragma once

#include <wh/controls/panel/panel_cell.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/match_view/hud/crafting_panel_picture.hh>
#include <wh/renderer/match_view/hud/panel_pages.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace wh::game {

// The panel's tabs, the one it shows marked.
using PanelPages = std::array<renderer::match_view::PanelPage, controls::CraftingTab::TABS>;
[[nodiscard]] PanelPages panel_pages(controls::PanelTab shown);

// `names` are the weapons' short ones, by kind; `colours` each active alliance's
// colour number.
[[nodiscard]] renderer::match_view::CraftingPanelScene crafting_scene(const sim::MatchState& match,
                                                                      const controls::WeaponPanel& panel,
                                                                      std::span<const std::string_view> names,
                                                                      std::int32_t line_height,
                                                                      std::span<const std::int32_t> colours);

}  // namespace wh::game
