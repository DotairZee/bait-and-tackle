// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel's crafting tab, in a match with crafting on: the parts the
// alliance has, a grid of the weapons a bench makes, and for the one chosen its
// family (itself and the kinds crafted after it), with a button to craft the one
// chosen there and one to dismantle it. The panel's own tabs, Weapons and
// Crafting, stand along the top of both of them, and its alliances' row stays
// at the bottom.
//
// Where each of those is, in the panel's own pixels, which weapons there are,
// and what is chosen; how it looks is the front end's.
#pragma once

#include <wh/controls/panel/panel_cell.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::controls {

// What the panel shows.
enum class PanelTab : std::uint8_t {
    WEAPONS,
    CRAFTING,
};

// This machine's team whose orders go to alliance `alliance`'s bench: the first
// of its player's there still in the match, or the first of them all when none
// is. 0 for none.
[[nodiscard]] std::int32_t crafting_team(const sim::MatchState& match, std::int32_t player, std::int32_t alliance);

class CraftingTab {
public:
    static constexpr std::int32_t COLUMNS = 14;
    static constexpr std::int32_t ALLIANCE_ROW = 16;
    // The rows of cells past the alliances': the two tabs and after them
    // the parts, the family, and the two buttons.
    static constexpr std::int32_t TAB_ROW = 17;
    static constexpr std::int32_t FAMILY_ROW = 18;
    static constexpr std::int32_t BUTTON_ROW = 19;
    static constexpr std::int32_t TABS = 2;
    static constexpr std::int32_t BUTTONS = 2;
    // The tabs' height, which the weapons' grid stands below.
    static constexpr std::int32_t TABS_HEIGHT = 29;
    static constexpr PanelCell NO_CELL{.column = -1, .row = -1};

    struct Room {
        std::int32_t line_height = 0;  // the panel font's
        std::int32_t below = 0;        // what the panel keeps under the last line
        // The alliances in their row, 0 where it isn't shown, and how far
        // apart they are.
        std::int32_t alliances = 0;
        std::int32_t alliance_pitch = 0;
        friend bool operator==(const Room&, const Room&) = default;
    };

    // The tab as `alliance`'s bench has it: what is chosen kept where it still
    // can be, else the first weapon.
    void lay_out(const sim::MatchState& match, std::int32_t player, std::int32_t alliance, const Room& room);

    // The team that gives the orders (crafting_team).
    [[nodiscard]] std::int32_t team() const { return team_; }

    [[nodiscard]] std::int32_t width() const;
    [[nodiscard]] std::int32_t height() const;

    // The weapons that aren't crafted after another, in kind order.
    [[nodiscard]] const std::vector<ids::Weapon>& bases() const { return bases_; }

    // The chosen one of them, first, and the kinds crafted after it.
    [[nodiscard]] const std::vector<ids::Weapon>& family() const { return family_; }

    // One of the bases, first, and the kinds crafted after it.
    [[nodiscard]] std::vector<ids::Weapon> family_of(const sim::MatchState& match, ids::Weapon base) const;

    // The weapon the buttons craft and dismantle: one of the family.
    [[nodiscard]] ids::Weapon chosen() const { return chosen_; }

    // One of bases(), and itself the one of its family.
    void choose_base(const sim::MatchState& match, std::size_t index);
    // One of family().
    void choose_kind(std::size_t index);

    // A tab's box, the same on both tabs' pages.
    [[nodiscard]] static PanelBox tab_box(std::int32_t tab);
    [[nodiscard]] static PanelBox part_box(std::int32_t part);
    // A weapon's icon's box, in the grid and in the family.
    [[nodiscard]] static PanelBox base_box(std::int32_t index);
    [[nodiscard]] PanelBox family_box(std::int32_t index) const;
    [[nodiscard]] PanelBox button_box(std::int32_t button) const;
    // The line that names what is under the cursor; the lines about the one
    // chosen, beside its family; each button's line under it; and the line of
    // how the bench stands.
    [[nodiscard]] PanelBox name_box() const;
    [[nodiscard]] PanelBox about_box() const;
    [[nodiscard]] PanelBox note_box(std::int32_t button) const;
    [[nodiscard]] PanelBox status_box() const;

    // The cell at a place, NO_CELL between them.
    [[nodiscard]] PanelCell cell_at(std::int32_t x, std::int32_t y) const;
    // A cell's box, an alliance's too; an empty one for a cell it hasn't.
    [[nodiscard]] PanelBox box_of(PanelCell cell) const;
    // The grid's cell of the chosen one's family.
    [[nodiscard]] PanelCell base_cell() const;
    // A cell over from `from`, held at the ends: the next row's nearest cell.
    // The chosen one's from none.
    [[nodiscard]] PanelCell stepped(PanelCell from, std::int32_t columns, std::int32_t rows) const;

    friend bool operator==(const CraftingTab&, const CraftingTab&) = default;

private:
    [[nodiscard]] std::int32_t grid_rows() const;
    // How many cells a row has.
    [[nodiscard]] std::int32_t cells_in(std::int32_t row) const;
    // The family of base_, and the one chosen in it.
    void find_family(const sim::MatchState& match);

    std::int32_t team_ = 0;
    std::int32_t alliance_ = 0;
    Room room_{};
    std::vector<ids::Weapon> bases_;
    std::vector<ids::Weapon> family_;
    ids::Weapon base_ = ids::Weapon::NONE;
    ids::Weapon chosen_ = ids::Weapon::NONE;
};

}  // namespace wh::controls
