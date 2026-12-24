// SPDX-License-Identifier: GPL-3.0-or-later
// Where things are on the weapon panel: a cell by its column and row, and a box
// of the panel's own pixels.
#pragma once

#include <cstdint>

namespace wh::controls {

// A cell of the grid, of the alliances' row (row 16), or in a match with
// crafting on of the rows past it: the tabs' at the top (CraftingTab::TAB_ROW)
// and the crafting tab's own.
struct PanelCell {
    std::int32_t column = 0;
    std::int32_t row = 0;
    friend bool operator==(const PanelCell&, const PanelCell&) = default;
};

struct PanelBox {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;

    [[nodiscard]] bool holds(std::int32_t x, std::int32_t y) const {
        return x >= left && x < left + width && y >= top && y < top + height;
    }

    [[nodiscard]] std::int32_t middle_x() const { return left + (width / 2); }

    [[nodiscard]] std::int32_t middle_y() const { return top + (height / 2); }

    friend bool operator==(const PanelBox&, const PanelBox&) = default;
};

}  // namespace wh::controls
