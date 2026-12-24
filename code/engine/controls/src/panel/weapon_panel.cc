// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/controls/panel/weapon_panel.hh>

#include <commands/match_view.hh>
#include <commands/pixels.hh>

#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <span>
#include <utility>

namespace wh::controls {

namespace {

// The grid's place in the panel and the alliances' row's height.
constexpr std::int32_t GRID_LEFT = 33;
constexpr std::int32_t GRID_TOP = 0;
constexpr std::int32_t ALLIANCE_ROW_HEIGHT = 23;
// The alliances' cells start this far left of the grid.
constexpr std::int32_t TABS_LEFT = 32;
// The panel's drawing buffer, which bounds it: WA's 256 by 480, and as much
// more to the right as a Bait & Tackle match's own columns may take.
constexpr std::int32_t BUFFER_WIDTH = 412;
constexpr std::int32_t BUFFER_HEIGHT = 480;
// The tallest panel that shows whole on the smallest screen, 480 lines: it
// stands 24 above the screen's bottom.
constexpr std::int32_t MOST_HEIGHT = 456;
// The rows a Bait & Tackle match's own kinds fill beside WA's before they take
// another column.
constexpr std::int32_t FEWEST_ROWS_BESIDE = 7;
constexpr std::int32_t MOST_COLUMNS_BESIDE = WeaponGrid::MOST_COLUMNS - WeaponGrid::COLUMNS;
constexpr std::int32_t FIRST_KIND = 1;
constexpr std::int32_t LAST_KIND = 70;
// The stock's retreat and sudden-death amounts, kinds 67..70.
constexpr std::int32_t FIRST_AMOUNT = 67;

[[nodiscard]] std::int32_t high(std::int32_t fixed) { return fixed >> 16; }

// `value` held within 0..count - 1 the way WA.exe does: an unsigned test,
// then the sign picks the end.
[[nodiscard]] std::int32_t bounded(std::int32_t value, std::int32_t count) {
    if (std::bit_cast<std::uint32_t>(value) > std::bit_cast<std::uint32_t>(count - 1)) {
        return value < 0 ? 0 : count - 1;
    }

    return value;
}

// The number of `alliance`'s bench's next order, which each order it takes
// moves on; none in a match without crafting, or with no alliance (-1).
[[nodiscard]] std::optional<std::int32_t> orders_taken(const sim::MatchState& match, std::int32_t alliance) {
    const auto& benches = match.bt.crafting.benches;
    const auto at = static_cast<std::size_t>(alliance);
    if (!match.setup.bt.crafting.on || at >= benches.size()) {
        return std::nullopt;
    }

    return benches[at].next_order;
}

}  // namespace

void WeaponPanel::start(const sim::MatchState& match, std::int32_t player, bool playback, std::int32_t line_height) {
    *this = WeaponPanel{};
    line_height_ = line_height;
    stale_ = true;
    crafting_ = !playback && match.setup.bt.on && match.setup.bt.crafting.on;
    const sim::Settings& settings = match.settings;
    std::array<bool, MAX_ALLIANCES> shown{};
    const auto alliances = std::min<std::int32_t>(settings.alliance_count, static_cast<std::int32_t>(MAX_ALLIANCES));

    if (playback) {
        active_count_ = alliances;

        for (std::int32_t index = 0; index < alliances; ++index) {
            active_[static_cast<std::size_t>(index)] = index;
        }

        alliance_index_ = 0;
        multiple_alliances_ = active_count_ > 1;
        return;
    }

    alliance_index_ = -1;
    const std::size_t teams = std::min<std::size_t>(settings.team_count, settings.roster.size());
    for (std::size_t index = 0; index < teams; ++index) {
        if (settings.roster[index].player == player) {
            alliance_index_ = 0;
            const auto alliance = static_cast<std::size_t>(settings.roster[index].alliance);
            if (alliance < MAX_ALLIANCES) {
                shown[alliance] = true;
            }
        }
    }

    for (std::int32_t alliance = 0; alliance < alliances; ++alliance) {
        if (shown[static_cast<std::size_t>(alliance)]) {
            active_[static_cast<std::size_t>(active_count_++)] = alliance;
        }
    }

    multiple_alliances_ = settings.rules().panel_shows_every_alliance() && active_count_ > 1;
}

std::int32_t WeaponPanel::alliance() const { return active_alliance(alliance_index_); }

std::int32_t WeaponPanel::active_alliance(std::int32_t index) const {
    return index >= 0 && index < static_cast<std::int32_t>(MAX_ALLIANCES) ? active_[static_cast<std::size_t>(index)]
                                                                          : -1;
}

std::int32_t WeaponPanel::below() const {
    constexpr std::int32_t UNDER_ALLIANCES = 27;
    constexpr std::int32_t UNDER_EDGE = 6;
    return multiple_alliances_ ? UNDER_ALLIANCES : UNDER_EDGE;
}

PanelCell WeaponPanel::cell_at(std::int32_t x, std::int32_t y) const {
    if (tab_ == PanelTab::CRAFTING) {
        return crafting_tab_.cell_at(x, y);
    }

    // The tabs above the grid, the last with the rest of the row.
    if (crafting_ && y < grid_y_) {
        return {.column = bounded(x / CraftingTab::tab_box(0).width, CraftingTab::TABS), .row = CraftingTab::TAB_ROW};
    }

    if (multiple_alliances_ && y >= height_ - ALLIANCE_ROW_HEIGHT) {
        constexpr std::int32_t WA_TABS = 6;
        return {.column = bounded((x - grid_x_ + TABS_LEFT) / tab_pitch(), std::max(active_count_, WA_TABS)),
                .row = ALLIANCE_ROW};
    }

    const std::int32_t column = (x - grid_x_ + 2) / CELL_SIZE;
    const std::int32_t row = (y - grid_y_ - 3) / CELL_SIZE;
    return {.column = bounded(column, grid_.column_count), .row = bounded(row, grid_.row_count)};
}

std::array<std::int32_t, 2> WeaponPanel::cell_center(PanelCell cell) const {
    const std::int32_t column = bounded(cell.column, grid_.column_count);
    const std::int32_t row = bounded(cell.row, grid_.row_count);
    return {to_fixed(grid_x_ + CELL_SIZE * column + 18), to_fixed(grid_y_ + CELL_SIZE * row + 25)};
}

std::int32_t WeaponPanel::alliance_under_cursor() const {
    if (tab_ == PanelTab::CRAFTING) {
        return hovered_cell_.row == ALLIANCE_ROW ? hovered_cell_.column : -2;
    }

    if (grid_.column_count <= 0 || grid_.row_count <= 0) {
        return -2;
    }

    const PanelCell cell = cell_at(high(cursor_x_), high(cursor_y_));
    if (!multiple_alliances_ || cell.row != ALLIANCE_ROW) {
        return -2;
    }

    return cell.column >= active_count_ ? -1 : cell.column;
}

WeaponPanel::Hovered WeaponPanel::hovered() const {
    if (grid_.column_count <= 0 || grid_.row_count <= 0) {
        return {};
    }

    const PanelCell cell = cell_at(high(cursor_x_), high(cursor_y_));
    if ((multiple_alliances_ && cell.row == ALLIANCE_ROW) || cell.row == CraftingTab::TAB_ROW) {
        return {};
    }

    const auto row = static_cast<std::size_t>(cell.row);
    return {.weapon = grid_.cells[row][static_cast<std::size_t>(cell.column)],
            .group = grid_.beside(cell.column) ? WeaponGrid::BT_GROUP : grid_.row_groups[row],
            .column = cell.column};
}

bool WeaponPanel::matches_own_alliance(const sim::MatchState& match) const {
    if (!may_choose_ || team_ == 0) {
        return false;
    }

    return alliance() == match.settings.roster[static_cast<std::size_t>(team_ - 1)].alliance;
}

bool WeaponPanel::unusable(const sim::MatchState& match, sim::Weapon weapon) const {
    // WA's kinds end at 70, the last of the amounts.
    if (sim::stock_delay(match, static_cast<std::size_t>(alliance()), weapon) != 0 ||
        (!ids::bt_weapon(weapon) && std::to_underlying(weapon) >= FIRST_AMOUNT)) {
        return true;
    }

    if (team_ == 0) {
        return false;
    }

    if (weapon == sim::Weapon::SELECT_WORM && !has_two_living_worms(match, team_)) {
        return true;
    }

    const sim::WeaponDef& definition = sim::weapon_def(match.setup, weapon);
    const sim::TeamRecord& record = match.data.teams.teams[static_cast<std::size_t>(team_ - 1)];

    // A utility already in use, by its bit in the team's flags.
    if (definition.aim_style == sim::AimStyle::IN_PLACE &&
        definition.type == std::to_underlying(sim::InPlaceType::UTILITY) &&
        !match.settings.rules().tools_not_refused_by_bits() &&
        ((1U << static_cast<std::uint32_t>(definition.parameter)) & record.flags) != 0) {
        return true;
    }

    if (ids::crafted_from(weapon) != sim::Weapon::TELEPORT) {
        const std::uint32_t worm = record.active_worm;
        if (worm == 0 || record.worms[worm - 1].control_state == sim::WormState::AWAITING_SPAWN) {
            return true;
        }
    }

    return false;
}

void WeaponPanel::set_team(const sim::MatchState& match, std::int32_t team) {
    team_ = team;

    if (team == 0) {
        return;
    }

    const std::int32_t alliance = match.settings.roster[static_cast<std::size_t>(team - 1)].alliance;

    for (std::int32_t index = 0; index < active_count_; ++index) {
        if (active_[static_cast<std::size_t>(index)] == alliance) {
            if (index != alliance_index_) {
                alliance_index_ = index;
                stale_ = true;
            }

            return;
        }
    }
}

void WeaponPanel::choose_alliance(std::int32_t index) {
    alliance_index_ = index;
    stale_ = true;
}

void WeaponPanel::set_may_choose(bool may_choose, bool has_display) {
    if (may_choose_ == may_choose) {
        return;
    }

    may_choose_ = may_choose;

    if (has_display) {
        stale_ = true;
    }
}

void WeaponPanel::open_panel(FocusStack& pointer_stack) {
    open_ = true;
    pick_asked_ = false;
    close_asked_ = false;
    order_.reset();

    if (tab_wanted_ != PanelTab::WEAPONS) {
        show_tab(PanelTab::WEAPONS, true);
    }

    if (!place_.held()) {
        place_ = pointer_stack.acquire(PANEL_PRIORITY);
    }

    slide_target_ = math::Fixed::ONE_RAW;
}

void WeaponPanel::close(FocusStack& pointer_stack) {
    open_ = false;
    pick_asked_ = false;
    close_asked_ = false;
    pointer_stack.release(place_);
    slide_target_ = 0;
}

void WeaponPanel::push_motion(std::int32_t dx, std::int32_t dy) {
    if (dx != 0) {
        pending_x_ = dx;
    }

    if (dy != 0) {
        pending_y_ = dy;
    }
}

// The motion added to the cursor, wrapping as WA.exe's add does. WA.exe also
// eases the cursor toward a cell's middle by two amounts that stay zero, so
// that part never runs and is left out.
void WeaponPanel::apply_motion() {
    if (pending_x_ == 0 && pending_y_ == 0) {
        return;
    }

    move_cursor(math::wrapping_add(cursor_x_, pending_x_), math::wrapping_add(cursor_y_, pending_y_));
    pending_y_ = 0;
    pending_x_ = 0;
}

// A new cell under the cursor redraws the one it left, then frames itself and
// names its weapon.
void WeaponPanel::move_cursor(std::int32_t x, std::int32_t y) {
    const std::int32_t right = to_fixed(width_);
    const std::int32_t bottom = to_fixed(height_);
    cursor_x_ = x < 0 ? 0 : (x <= right ? x : right);
    cursor_y_ = y < 0 ? 0 : (y <= bottom ? y : bottom);
    const PanelCell cell = cell_at(high(cursor_x_), high(cursor_y_));
    if (cell == hovered_cell_) {
        return;
    }

    // WA.exe asks that the cell left has a column and a row; it has both or
    // neither (none since the rebuild).
    if (hovered_cell_.row >= 0) {
        redraws_.emplace_back(CellRedrawn{.cell = hovered_cell_, .hovered = false});
    }

    // WA.exe also asks that the new cell is not negative, which cell_at
    // never gives on the cursor's pixels.
    redraws_.emplace_back(CellRedrawn{.cell = cell, .hovered = true});
    redraws_.emplace_back(NameLineRedrawn{.cell = cell});
    hovered_cell_ = cell;
}

void WeaponPanel::point_at(PanelCell cell) {
    if (tab_ == PanelTab::CRAFTING || cell.row == CraftingTab::TAB_ROW) {
        const PanelBox box = crafting_tab_.box_of(cell);
        move_cursor(to_fixed(box.middle_x()), to_fixed(box.middle_y()));
    } else if (multiple_alliances_ && cell.row == ALLIANCE_ROW) {
        const std::int32_t x = grid_x_ - TABS_LEFT + (tab_pitch() * cell.column) + (tab_pitch() / 2);
        move_cursor(to_fixed(x), to_fixed(height_ - (ALLIANCE_ROW_HEIGHT / 2)));
    } else {
        const auto middle = cell_center(cell);
        move_cursor(middle[0], middle[1]);
    }

    hovered_weapon_ = hovered().weapon;
}

void WeaponPanel::step(std::int32_t columns, std::int32_t rows) {
    if (tab_ == PanelTab::CRAFTING) {
        point_at(crafting_tab_.stepped(hovered_cell_, columns, rows));
        return;
    }

    // The rows the cursor goes through, and the cells filled in each.
    std::vector<std::int32_t> order;
    order.reserve(static_cast<std::size_t>(grid_.row_count) + 2);

    if (crafting_) {
        order.push_back(CraftingTab::TAB_ROW);
    }

    for (std::int32_t row = 0; row < grid_.row_count; ++row) {
        order.push_back(row);
    }

    if (multiple_alliances_) {
        order.push_back(ALLIANCE_ROW);
    }

    // The columns filled in a row, from the left.
    const auto filled = [this](std::int32_t row) {
        std::vector<std::int32_t> columns_filled;
        const bool tabs = row == CraftingTab::TAB_ROW;
        const std::int32_t count = tabs ? CraftingTab::TABS : row == ALLIANCE_ROW ? active_count_ : grid_.column_count;
        for (std::int32_t column = 0; column < count; ++column) {
            if (tabs || row == ALLIANCE_ROW ||
                grid_.cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] != sim::Weapon::NONE) {
                columns_filled.push_back(column);
            }
        }

        return columns_filled;
    };

    if (order.empty()) {
        return;
    }

    const auto at = std::ranges::find(order, hovered_cell_.row);
    const bool on_cell = at != order.end();
    const auto last = static_cast<std::int32_t>(order.size()) - 1;
    const auto index = static_cast<std::int32_t>(on_cell ? at - order.begin() : 0);
    const std::int32_t row = order[static_cast<std::size_t>(std::clamp(index + (on_cell ? rows : 0), 0, last))];
    const std::vector<std::int32_t> stops = filled(row);
    if (!on_cell || stops.empty()) {
        point_at({.column = 0, .row = row});
        return;
    }

    // The last one at or left of the cursor's column, or right of it when
    // there is none; then as many further along, the first of them that one
    // when the cursor is on an empty cell and goes left.
    const std::int32_t from = rows == 0 ? hovered_cell_.column : hovered_cell_.column + columns;
    const auto before = static_cast<std::int32_t>(std::ranges::upper_bound(stops, from) - stops.begin()) - 1;
    const bool from_empty = !std::ranges::contains(stops, from);
    const std::int32_t to = before + (rows == 0 ? columns : 0) + (rows == 0 && columns < 0 && from_empty ? 1 : 0);
    point_at({.column = stops[static_cast<std::size_t>(std::clamp(to, 0, static_cast<std::int32_t>(stops.size()) - 1))],
              .row = row});
}

// Below WA's rows as wide as those while two rows hold them and the panel has
// room (`most_rows` in all), beside them from the top otherwise: in as few
// columns as WA's rows leave them, or seven rows where WA's are fewer.
void WeaponPanel::place_own_kinds(std::span<const sim::Weapon> own, std::int32_t most_rows, std::int32_t& rows,
                                  std::int32_t& columns) {
    if (own.empty()) {
        return;
    }

    const auto count = static_cast<std::int32_t>(own.size());
    const auto rows_for = [count](std::int32_t across) { return (count + across - 1) / across; };
    const std::int32_t below = rows_for(WeaponGrid::COLUMNS);
    std::int32_t across = WeaponGrid::COLUMNS;
    std::int32_t first_row = rows;
    if (below > static_cast<std::int32_t>(WeaponGrid::BT_ROWS) || rows + below > most_rows) {
        across = std::min(rows_for(std::max(rows, FEWEST_ROWS_BESIDE)), MOST_COLUMNS_BESIDE);
        first_row = 0;
        grid_.own_column = WeaponGrid::COLUMNS;
        columns = WeaponGrid::COLUMNS + across;
    }

    for (const std::int32_t filled = first_row + rows_for(across); rows < filled; ++rows) {
        grid_.row_groups[static_cast<std::size_t>(rows)] = WeaponGrid::BT_GROUP;
    }

    for (std::int32_t index = 0; index < count; ++index) {
        const PanelCell cell{.column = grid_.own_column + (index % across), .row = first_row + (index / across)};
        grid_.cells[static_cast<std::size_t>(cell.row)][static_cast<std::size_t>(cell.column)] =
            own[static_cast<std::size_t>(index)];
    }
}

void WeaponPanel::show_tab(PanelTab tab, bool into) {
    tab_wanted_ = tab;
    into_tab_ = into;
    stale_ = true;
}

void WeaponPanel::enter_tab() {
    if (!into_tab_) {
        point_at({.column = static_cast<std::int32_t>(tab_), .row = CraftingTab::TAB_ROW});
    } else {
        point_at(tab_ == PanelTab::CRAFTING ? crafting_tab_.base_cell() : PanelCell{.column = 0, .row = 0});
    }
}

void WeaponPanel::rebuild_crafting(const sim::MatchState& match, std::int32_t player) {
    const bool entered = std::exchange(tab_, PanelTab::CRAFTING) != PanelTab::CRAFTING;
    const PanelCell was = hovered_cell_;
    grid_ = WeaponGrid{};
    crafting_tab_.lay_out(match, player, alliance(),
                          {.line_height = line_height_,
                           .below = below(),
                           .alliances = multiple_alliances_ ? active_count_ : 0,
                           .alliance_pitch = tab_pitch()});
    width_ = crafting_tab_.width();
    height_ = crafting_tab_.height();
    redraws_.assign(1, GridRedrawn{});
    hovered_cell_ = CraftingTab::NO_CELL;

    if (entered) {
        enter_tab();
    } else if (const PanelBox box = crafting_tab_.box_of(was); box != PanelBox{}) {
        // A weapon more or less in the grid may have moved it.
        const bool there = box.holds(high(cursor_x_), high(cursor_y_));
        move_cursor(there ? cursor_x_ : to_fixed(box.middle_x()), there ? cursor_y_ : to_fixed(box.middle_y()));
    } else {
        move_cursor(cursor_x_, cursor_y_);
    }
}

sim::CraftOrder WeaponPanel::order_of(std::int32_t button) const {
    return {.team = crafting_tab_.team(),
            .action = button == 0 ? sim::CraftAction::MAKE : sim::CraftAction::BREAK_DOWN,
            .weapon = crafting_tab_.chosen()};
}

PanelCue WeaponPanel::pick_crafting(const sim::MatchState& match, bool steps) {
    const PanelCell cell = hovered_cell_;
    const auto takes = [&](std::int32_t button) {
        return !order_waits() && sim::craft_refusal(match, order_of(button)) == sim::CraftRefusal::NONE;
    };
    if (cell == CraftingTab::NO_CELL || cell.row == CraftingTab::TAB_ROW) {
        return PanelCue::REFUSED;
    }

    if (cell.row == CraftingTab::BUTTON_ROW) {
        if (!takes(cell.column)) {
            return PanelCue::REFUSED;
        }

        order_ = order_of(cell.column);
        return PanelCue::TAKEN;
    }

    if (cell.row == CraftingTab::FAMILY_ROW) {
        crafting_tab_.choose_kind(static_cast<std::size_t>(cell.column));
    } else {
        crafting_tab_.choose_base(match, (static_cast<std::size_t>(cell.row) * std::size_t{CraftingTab::COLUMNS}) +
                                             static_cast<std::size_t>(cell.column));
    }

    if (steps) {
        const bool more = cell.row != CraftingTab::FAMILY_ROW && crafting_tab_.family().size() > 1;
        point_at(more ? PanelCell{.column = 0, .row = CraftingTab::FAMILY_ROW}
                      : PanelCell{.column = !takes(0) && takes(1) ? 1 : 0, .row = CraftingTab::BUTTON_ROW});
    }

    return PanelCue::TAKEN;
}

std::optional<PanelCue> WeaponPanel::press(const sim::MatchState& match, const PanelPresses& presses, bool clicked) {
    if (presses.columns != 0 || presses.rows != 0) {
        step(presses.columns, presses.rows);
    }

    if (!crafting_) {
        return std::nullopt;
    }

    if (presses.crafting) {
        show_tab(tab_ == PanelTab::CRAFTING ? PanelTab::WEAPONS : PanelTab::CRAFTING, true);
        return PanelCue::TAKEN;
    }

    if (!clicked && !presses.pick) {
        return std::nullopt;
    }

    if (hovered_cell_.row == CraftingTab::TAB_ROW && hovered_cell_.column < CraftingTab::TABS) {
        show_tab(static_cast<PanelTab>(hovered_cell_.column), false);
        return PanelCue::TAKEN;
    }

    if (tab_ != PanelTab::CRAFTING || hovered_cell_.row == ALLIANCE_ROW) {
        return std::nullopt;
    }

    return pick_crafting(match, !clicked);
}

// The grid and the cursor; the drawing is the front end's.
void WeaponPanel::rebuild(const sim::MatchState& match, std::int32_t player, bool playback) {
    if (tab_wanted_ == PanelTab::CRAFTING) {
        rebuild_crafting(match, player);
        return;
    }

    const bool entered = std::exchange(tab_, PanelTab::WEAPONS) != PanelTab::WEAPONS;
    const Hovered before = hovered();
    const PanelCell was = hovered_cell_;
    const bool was_beside = grid_.beside(was.column);
    const bool on_alliance_row = alliance_under_cursor() >= -1;
    const std::int32_t alliance_row_offset = on_alliance_row ? to_fixed(ALLIANCE_ROW_HEIGHT - height_) + cursor_y_ : 0;
    const std::int32_t shown = alliance();
    const bool on_tabs = hovered_cell_.row == CraftingTab::TAB_ROW;
    grid_x_ = GRID_LEFT;
    grid_y_ = crafting_ ? CraftingTab::TABS_HEIGHT : GRID_TOP;
    grid_ = WeaponGrid{};
    std::int32_t rows = 0;
    std::int32_t columns = WeaponGrid::COLUMNS;
    const sim::Settings& settings = match.settings;

    if ((playback && player == sim::SPECTATOR_PLAYER) || player_in_alliance(match, player, shown)) {
        const sim::AllianceInventory& stock = match.data.teams.inventories[static_cast<std::size_t>(shown)];

        for (std::int32_t group = 0; group < static_cast<std::int32_t>(WeaponGrid::WA_ROWS); ++group) {
            std::int32_t count = 0;
            for (std::int32_t kind = FIRST_KIND; kind <= LAST_KIND && count < WeaponGrid::COLUMNS; ++kind) {
                const auto index = static_cast<std::size_t>(kind);
                if (stock.counts[index] != 0 && (stock.flags[index] >= -1 || !settings.rules().panel_hides_delayed()) &&
                    match.setup.weapons[index].hotkey_group == group) {
                    grid_.cells[static_cast<std::size_t>(rows)][static_cast<std::size_t>(count++)] =
                        sim::weapon_kind(kind);
                }
            }

            if (count != 0) {
                grid_.row_groups[static_cast<std::size_t>(rows++)] = group;
            }
        }

        // A Bait & Tackle match's own kinds, in kind order.
        std::vector<sim::Weapon> own;
        if (match.setup.bt.on) {
            for (std::size_t index = 0; index < ids::BT_KIND_COUNT; ++index) {
                const sim::Weapon weapon = sim::weapon_kind(static_cast<std::int32_t>(ids::WEAPON_COUNT + index));
                if (ids::mounted_weapon(weapon)) {
                    continue;  // no team has one to choose
                }

                const auto at = static_cast<std::size_t>(shown);
                if (sim::stock_count(match, at, weapon) != 0 &&
                    (sim::stock_delay(match, at, weapon) >= -1 || !settings.rules().panel_hides_delayed())) {
                    own.push_back(weapon);
                }
            }
        }

        place_own_kinds(own, (MOST_HEIGHT - grid_y_ - line_height_ - below()) / CELL_SIZE, rows, columns);
    }

    grid_.row_count = rows;
    grid_.column_count = columns;
    width_ = std::min(grid_x_ + (CELL_SIZE * columns) - 1, BUFFER_WIDTH);
    height_ = std::min(grid_y_ + line_height_ + CELL_SIZE * rows + below(), BUFFER_HEIGHT);

    // An alliance shown that is not a live group leaves every row empty.
    for (std::int32_t index = 0; index < active_count_; ++index) {
        const std::int32_t alliance = active_[static_cast<std::size_t>(index)];
        if (std::bit_cast<std::uint32_t>(alliance) >= settings.alliance_count) {
            grid_ = WeaponGrid{.column_count = WeaponGrid::COLUMNS,
                               .row_count = static_cast<std::int32_t>(WeaponGrid::WA_ROWS)};

            for (std::size_t row = 0; row < WeaponGrid::WA_ROWS; ++row) {
                grid_.row_groups[row] = static_cast<std::int32_t>(row);
            }

            break;
        }
    }

    redraws_.assign(1, GridRedrawn{});
    hovered_cell_ = {.column = -1, .row = -1};

    if (entered) {
        enter_tab();
        return;
    }

    if (on_tabs) {
        move_cursor(cursor_x_, cursor_y_);
        return;
    }

    if (multiple_alliances_ && on_alliance_row) {
        cursor_y_ = to_fixed(height_ - ALLIANCE_ROW_HEIGHT) + alliance_row_offset;
        move_cursor(cursor_x_, cursor_y_);
        return;
    }

    // The cursor keeps its place in its cell.
    std::int32_t offset_x = to_fixed((high(cursor_x_) - grid_x_ + 2) % CELL_SIZE - 20);
    std::int32_t offset_y = to_fixed((high(cursor_y_) - grid_y_ - 3) % CELL_SIZE - 22);

    if (high(cursor_y_) - grid_y_ > CELL_SIZE * grid_.row_count) {
        offset_y = cursor_y_ - to_fixed(grid_y_) - grid_.row_count * to_fixed(CELL_SIZE) + to_fixed(5);
    }

    std::int32_t column = 0;
    std::int32_t row = 0;
    bool found = false;

    if (before.weapon != sim::Weapon::NONE) {
        for (row = 0; row < grid_.row_count; ++row) {
            const auto& cells = grid_.cells[static_cast<std::size_t>(row)];
            if (const auto at = std::ranges::find(cells, before.weapon); at != cells.end()) {
                column = static_cast<std::int32_t>(at - cells.begin());
                found = true;
                break;
            }
        }
    }

    if (!found && was_beside && grid_.own_column != 0) {
        // Its last one of a kind of the match's own gone: the same cell.
        column = was.column;
        row = was.row;
    } else if (!found) {
        for (row = 0; row < grid_.row_count; ++row) {
            if (grid_.row_groups[static_cast<std::size_t>(row)] >= before.group) {
                break;
            }
        }

        if (row < grid_.row_count) {
            // The first row of its group or after: the same column, past the
            // weapons the row has.
            if (grid_.row_groups[static_cast<std::size_t>(row)] > before.group) {
                offset_y = to_fixed(-22);
            }

            column = before.column;
            const std::int32_t last_column = grid_.own_column != 0 ? grid_.own_column - 1 : grid_.column_count - 1;

            while (column < last_column &&
                   grid_.cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] != sim::Weapon::NONE) {
                ++column;
                offset_x = to_fixed(-20);
            }
        }
    }

    column = bounded(column, grid_.column_count);
    row = bounded(row, grid_.row_count);
    move_cursor(to_fixed(CELL_SIZE * column + grid_x_ + 18) + offset_x,
                to_fixed(CELL_SIZE * row + grid_y_ + 25) + offset_y);
}

void WeaponPanel::update(const sim::MatchState& match, std::int32_t player, bool playback, std::int32_t step) {
    if (std::abs(slide_target_ - slide_) <= step) {
        slide_ = slide_target_;
    } else {
        slide_ += slide_target_ < slide_ ? -step : step;
    }

    if (!open_) {
        return;
    }

    // A bench's order may have changed the stock in the middle of a turn.
    if (const std::optional<std::int32_t> orders = orders_taken(match, alliance()); orders != orders_seen_) {
        orders_seen_ = orders;
        stale_ = true;
    }

    if (stale_) {
        rebuild(match, player, playback);
        stale_ = false;
    }

    hovered_weapon_ = hovered().weapon;

    if (hovered_weapon_ != sim::Weapon::NONE && unusable(match, hovered_weapon_)) {
        hovered_weapon_ = sim::Weapon::NONE;
    }

    apply_motion();
}

}  // namespace wh::controls
