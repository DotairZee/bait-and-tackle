// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel's pages in a match with crafting on, Weapons and Crafting:
// a tab for each along the top of the panel. WA's panel has none.
#pragma once

#include <cstdint>
#include <string_view>

namespace wh::renderer::match_view {

// A box of the panel's picture.
struct PanelBoxAt {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    friend bool operator==(const PanelBoxAt&, const PanelBoxAt&) = default;
};

struct PanelPage {
    std::string_view name{};
    PanelBoxAt tab{};
    bool shown = false;
    friend bool operator==(const PanelPage&, const PanelPage&) = default;
};

}  // namespace wh::renderer::match_view
