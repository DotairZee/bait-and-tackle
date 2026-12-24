// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/controls/panel/crafting_tab.hh>

#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <algorithm>
#include <cstdlib>

namespace wh::controls {

namespace {

// The icons and how far apart they are: WA's panel's.
constexpr std::int32_t ICON = 24;
constexpr std::int32_t CELL = 29;
// The first column's icon, and a row's below the line above it.
constexpr std::int32_t LEFT = 4;
constexpr std::int32_t ROW_TOP = 4;
// How far a cell goes to the left of its icon and above it.
constexpr std::int32_t CELL_LEFT = 2;
constexpr std::int32_t CELL_TOP = 1;
constexpr std::int32_t WIDTH = LEFT + (CELL * CraftingTab::COLUMNS) - 1;
// The tabs are as wide as WA's panel holds two of; the parts have the rest.
constexpr std::int32_t TAB_WIDTH = 88;
constexpr std::int32_t PARTS_LEFT = (TAB_WIDTH * CraftingTab::TABS) + 6;
constexpr std::int32_t PART_WIDTH = 55;
constexpr auto PARTS = static_cast<std::int32_t>(sim::CRAFTING_PARTS);
// The text's sides, the lines of the small font, and the room round a line.
constexpr std::int32_t TEXT_LEFT = 6;
constexpr std::int32_t SMALL_LINE = 12;
constexpr std::int32_t ABOUT_LINES = 2;
constexpr std::int32_t GAP = 4;
// No weapon has more than two kinds crafted after it.
constexpr std::int32_t MOST_FAMILY = 3;
constexpr std::int32_t ABOUT_LEFT = LEFT + (CELL * MOST_FAMILY) + GAP;
constexpr std::int32_t BUTTON_HEIGHT = 28;
constexpr std::int32_t BUTTON_WIDTH = (WIDTH - (LEFT * 2) - GAP) / CraftingTab::BUTTONS;

std::int32_t bottom_of(const PanelBox& box) { return box.top + box.height; }

// The match's bench makes it, or the alliance has some to dismantle.
bool shown(const sim::MatchState& match, std::int32_t alliance, ids::Weapon kind) {
    return sim::craftable(match, kind) ||
           (sim::recipe_of(kind) && sim::stock_count(match, static_cast<std::size_t>(alliance), kind) != 0);
}

}  // namespace

std::int32_t crafting_team(const sim::MatchState& match, std::int32_t player, std::int32_t alliance) {
    std::int32_t first = 0;
    const auto teams = std::min<std::size_t>(match.settings.team_count, match.settings.roster.size());
    for (std::size_t index = 0; index < teams; ++index) {
        const sim::RosterTeam& entry = match.settings.roster.at(index);
        if (entry.player != player || static_cast<std::uint8_t>(entry.alliance) != alliance) {
            continue;
        }

        const auto team = static_cast<std::int32_t>(index) + 1;
        if (match.data.teams.teams.at(index).eliminated == 0) {
            return team;
        }

        first = first == 0 ? team : first;
    }

    return first;
}

void CraftingTab::lay_out(const sim::MatchState& match, std::int32_t player, std::int32_t alliance, const Room& room) {
    team_ = crafting_team(match, player, alliance);
    alliance_ = alliance;
    room_ = room;
    bases_.clear();
    if (team_ != 0) {
        for (std::size_t index = 1; index < ids::ALL_WEAPON_COUNT; ++index) {
            const auto kind = static_cast<ids::Weapon>(index);
            if (ids::crafted_from(kind) == kind && shown(match, alliance, kind)) {
                bases_.push_back(kind);
            }
        }
    }

    if (!std::ranges::contains(bases_, base_)) {
        base_ = bases_.empty() ? ids::Weapon::NONE : bases_.front();
    }

    find_family(match);
}

std::vector<ids::Weapon> CraftingTab::family_of(const sim::MatchState& match, ids::Weapon base) const {
    std::vector<ids::Weapon> family{base};
    for (std::size_t index = ids::WEAPON_COUNT; index < ids::ALL_WEAPON_COUNT; ++index) {
        const auto kind = static_cast<ids::Weapon>(index);
        if (kind != base && ids::crafted_from(kind) == base && shown(match, alliance_, kind)) {
            family.push_back(kind);
        }
    }

    return family;
}

void CraftingTab::find_family(const sim::MatchState& match) {
    if (base_ == ids::Weapon::NONE) {
        family_.clear();
        chosen_ = ids::Weapon::NONE;
        return;
    }

    family_ = family_of(match, base_);
    if (!std::ranges::contains(family_, chosen_)) {
        chosen_ = base_;
    }
}

void CraftingTab::choose_base(const sim::MatchState& match, std::size_t index) {
    base_ = bases_.at(index);
    chosen_ = base_;
    find_family(match);
}

void CraftingTab::choose_kind(std::size_t index) { chosen_ = family_.at(index); }

std::int32_t CraftingTab::width() const { return WIDTH; }

std::int32_t CraftingTab::height() const { return bottom_of(status_box()) + room_.below; }

std::int32_t CraftingTab::grid_rows() const {
    return (static_cast<std::int32_t>(bases_.size()) + COLUMNS - 1) / COLUMNS;
}

PanelBox CraftingTab::tab_box(std::int32_t tab) {
    return {.left = TAB_WIDTH * tab, .top = 0, .width = TAB_WIDTH, .height = TABS_HEIGHT};
}

PanelBox CraftingTab::part_box(std::int32_t part) {
    return {.left = PARTS_LEFT + (PART_WIDTH * part), .top = 0, .width = PART_WIDTH, .height = TABS_HEIGHT};
}

PanelBox CraftingTab::base_box(std::int32_t index) {
    return {.left = LEFT + (CELL * (index % COLUMNS)),
            .top = TABS_HEIGHT + ROW_TOP + (CELL * (index / COLUMNS)),
            .width = ICON,
            .height = ICON};
}

PanelBox CraftingTab::name_box() const {
    return {.left = TEXT_LEFT,
            .top = TABS_HEIGHT + (CELL * grid_rows()) + GAP,
            .width = WIDTH - (TEXT_LEFT * 2),
            .height = room_.line_height};
}

PanelBox CraftingTab::about_box() const {
    return {.left = ABOUT_LEFT,
            .top = bottom_of(name_box()) + GAP,
            .width = WIDTH - ABOUT_LEFT - TEXT_LEFT,
            .height = room_.line_height + (SMALL_LINE * ABOUT_LINES)};
}

PanelBox CraftingTab::family_box(std::int32_t index) const {
    return {.left = LEFT + (CELL * index), .top = about_box().top + CELL_TOP, .width = ICON, .height = ICON};
}

PanelBox CraftingTab::button_box(std::int32_t button) const {
    return {.left = LEFT + ((BUTTON_WIDTH + GAP) * button),
            .top = bottom_of(about_box()) + GAP,
            .width = BUTTON_WIDTH,
            .height = BUTTON_HEIGHT};
}

PanelBox CraftingTab::note_box(std::int32_t button) const {
    const PanelBox box = button_box(button);
    return {.left = box.left + CELL_LEFT, .top = bottom_of(box) + 1, .width = box.width, .height = SMALL_LINE};
}

PanelBox CraftingTab::status_box() const {
    return {.left = TEXT_LEFT, .top = bottom_of(note_box(0)), .width = WIDTH - (TEXT_LEFT * 2), .height = SMALL_LINE};
}

std::int32_t CraftingTab::cells_in(std::int32_t row) const {
    switch (row) {
    case ALLIANCE_ROW:
        return room_.alliances;
    case TAB_ROW:
        return TABS + PARTS;
    case FAMILY_ROW:
        return static_cast<std::int32_t>(family_.size());
    case BUTTON_ROW:
        return family_.empty() ? 0 : BUTTONS;
    default:
        return row < 0 ? 0 : std::clamp(static_cast<std::int32_t>(bases_.size()) - (row * COLUMNS), 0, COLUMNS);
    }
}

PanelBox CraftingTab::box_of(PanelCell cell) const {
    if (cell.column < 0 || cell.column >= cells_in(cell.row)) {
        return {};
    }

    const auto cell_round = [](const PanelBox& icon) {
        return PanelBox{.left = icon.left - CELL_LEFT, .top = icon.top - CELL_TOP, .width = CELL, .height = CELL};
    };
    switch (cell.row) {
    case ALLIANCE_ROW:
        return {.left = room_.alliance_pitch * cell.column,
                .top = height() - room_.below + GAP,
                .width = room_.alliance_pitch,
                .height = room_.below - GAP};
    case TAB_ROW:
        return cell.column < TABS ? tab_box(cell.column) : part_box(cell.column - TABS);
    case FAMILY_ROW:
        return cell_round(family_box(cell.column));
    case BUTTON_ROW:
        return button_box(cell.column);
    default:
        return cell_round(base_box((cell.row * COLUMNS) + cell.column));
    }
}

PanelCell CraftingTab::cell_at(std::int32_t x, std::int32_t y) const {
    const auto found_in = [&](std::int32_t row) {
        for (std::int32_t column = 0; column < cells_in(row); ++column) {
            if (box_of({.column = column, .row = row}).holds(x, y)) {
                return column;
            }
        }

        return NO_CELL.column;
    };
    for (std::int32_t row = 0; row <= BUTTON_ROW; ++row) {
        if (const std::int32_t column = found_in(row); column != NO_CELL.column) {
            return {.column = column, .row = row};
        }
    }

    return NO_CELL;
}

PanelCell CraftingTab::base_cell() const {
    const auto at = static_cast<std::int32_t>(std::ranges::find(bases_, base_) - bases_.begin());
    return at < static_cast<std::int32_t>(bases_.size()) ? PanelCell{.column = at % COLUMNS, .row = at / COLUMNS}
                                                         : PanelCell{.column = 0, .row = TAB_ROW};
}

PanelCell CraftingTab::stepped(PanelCell from, std::int32_t columns, std::int32_t rows) const {
    // The rows there are, from the top.
    std::vector<std::int32_t> order{TAB_ROW};
    for (std::int32_t row = 0; row < grid_rows(); ++row) {
        order.push_back(row);
    }

    for (const std::int32_t row : {FAMILY_ROW, BUTTON_ROW, ALLIANCE_ROW}) {
        if (cells_in(row) != 0) {
            order.push_back(row);
        }
    }

    const auto at = std::ranges::find(order, from.row);
    if (at == order.end()) {
        return base_cell();
    }

    const std::int32_t index = static_cast<std::int32_t>(at - order.begin()) + rows;
    const std::int32_t row =
        order.at(static_cast<std::size_t>(std::clamp(index, 0, static_cast<std::int32_t>(order.size()) - 1)));
    if (row == from.row) {
        return {.column = std::clamp(from.column + columns, 0, cells_in(row) - 1), .row = row};
    }

    // The next row's nearest.
    const std::int32_t x = box_of(from).middle_x();
    PanelCell nearest{.column = 0, .row = row};
    for (std::int32_t column = 1; column < cells_in(row); ++column) {
        const PanelCell cell{.column = column, .row = row};
        if (std::abs(box_of(cell).middle_x() - x) < std::abs(box_of(nearest).middle_x() - x)) {
            nearest = cell;
        }
    }

    return nearest;
}

}  // namespace wh::controls
