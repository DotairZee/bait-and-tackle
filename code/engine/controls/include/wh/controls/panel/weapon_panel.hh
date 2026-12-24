// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel: the grid of the weapons an alliance has, opened with the
// pointer's second button, moved over with the pointer and picked from with its
// first (driven on message PRODUCE_INPUT and every displayed frame, refreshed as WA.exe
// refreshes it). It is this machine's, outside the sync stream; a weapon picked
// becomes command 51.
//
// The grid has a row for each function-key group the alliance has a weapon
// in, five weapons a row in kind order, and below them a row of alliances
// when this machine's player sees more than one. A Bait & Tackle match's own
// kinds have a row or two below WA's, or columns beside them when they are
// more, so that the panel is never too tall for the smallest screen. In a match
// with crafting on two tabs stand above the grid, Weapons and Crafting, and the
// second shows the crafting bench in the grid's place (CraftingTab).
//
// Positions are in the panel's own pixels, 16.16 where WA.exe keeps them so;
// the panel's look (where it is on screen, its slide, its highlight) is the
// front end's.
#pragma once

#include <wh/controls/focus/focus_handle.hh>
#include <wh/controls/focus/focus_stack.hh>
#include <wh/controls/panel/crafting_tab.hh>
#include <wh/controls/panel/panel_cell.hh>
#include <wh/controls/panel/panel_presses.hh>
#include <wh/ids/teams.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace wh::controls {

struct WeaponGrid {
    // WA's columns, and with as many as eight more beside them for a Bait &
    // Tackle match's own kinds.
    static constexpr std::int32_t COLUMNS = 5;
    static constexpr std::int32_t MOST_COLUMNS = 13;
    // WA's thirteen rows, one a function-key group, and in a Bait & Tackle
    // match up to two more for its own kinds.
    static constexpr std::size_t WA_ROWS = 13;
    static constexpr std::size_t BT_ROWS = 2;
    static constexpr std::size_t MAX_ROWS = WA_ROWS + BT_ROWS;
    // The group the Bait & Tackle rows are shown as.
    static constexpr std::int32_t BT_GROUP = 13;

    std::int32_t column_count = 0;
    std::int32_t row_count = 0;
    // The first column of a Bait & Tackle match's own kinds when they stand
    // beside WA's rows: 0 when they are in rows below them, or there are none.
    std::int32_t own_column = 0;
    // The weapon kinds, NONE for an empty cell.
    std::array<std::array<sim::Weapon, MOST_COLUMNS>, MAX_ROWS> cells{};
    // Each row's function-key group, that of WA's columns when others stand
    // beside them.
    std::array<std::int32_t, MAX_ROWS> row_groups{};

    // A column of the match's own kinds beside WA's rows.
    [[nodiscard]] bool beside(std::int32_t column) const { return own_column != 0 && column >= own_column; }

    friend bool operator==(const WeaponGrid&, const WeaponGrid&) = default;
};

// What WA.exe redraws of the panel's picture as the panel is used, for the
// front end to draw in the same order: the whole grid, a cell framed as under
// the cursor or not, and the line naming a cell's weapon.
struct GridRedrawn {
    friend bool operator==(const GridRedrawn&, const GridRedrawn&) = default;
};

struct CellRedrawn {
    PanelCell cell{};
    bool hovered = false;
    friend bool operator==(const CellRedrawn&, const CellRedrawn&) = default;
};

struct NameLineRedrawn {
    PanelCell cell{};
    friend bool operator==(const NameLineRedrawn&, const NameLineRedrawn&) = default;
};

using PanelRedraw = std::variant<GridRedrawn, CellRedrawn, NameLineRedrawn>;

// What the panel tells the front end to play as it is used.
enum class PanelCue : std::uint8_t {
    NONE,
    TAKEN,    // sound 119: a weapon or an alliance picked
    REFUSED,  // sound 120: nothing to pick there, or nothing to open
};

class WeaponPanel {
public:
    static constexpr std::int32_t ALLIANCE_ROW = CraftingTab::ALLIANCE_ROW;
    static constexpr std::int32_t CELL_SIZE = 29;
    static constexpr std::size_t MAX_ALLIANCES = ids::MOST_TEAMS;

    // The alliances this machine's player sees, every one while it plays a
    // recording (`playback`). `line_height` is the panel font's (font 15's
    // space), which the panel's height counts.
    void start(const sim::MatchState& match, std::int32_t player, bool playback, std::int32_t line_height);

    [[nodiscard]] bool open() const { return open_; }

    [[nodiscard]] std::int32_t team() const { return team_; }

    [[nodiscard]] std::int32_t alliance_index() const { return alliance_index_; }

    [[nodiscard]] std::int32_t alliance() const;

    [[nodiscard]] std::int32_t active_count() const { return active_count_; }

    [[nodiscard]] std::int32_t active_alliance(std::int32_t index) const;

    [[nodiscard]] bool multiple_alliances() const { return multiple_alliances_; }

    // How far apart the alliances' tabs are: a cell, and with more than WA.exe's
    // six as far as fits them all in the six's width.
    [[nodiscard]] std::int32_t tab_pitch() const {
        constexpr auto WA_TABS = static_cast<std::int32_t>(ids::WA_TEAMS);
        return active_count_ <= WA_TABS ? CELL_SIZE : WA_TABS * CELL_SIZE / active_count_;
    }

    [[nodiscard]] const WeaponGrid& grid() const { return grid_; }

    [[nodiscard]] std::int32_t width() const { return width_; }

    [[nodiscard]] std::int32_t height() const { return height_; }

    [[nodiscard]] std::int32_t cursor_x() const { return cursor_x_; }

    [[nodiscard]] std::int32_t cursor_y() const { return cursor_y_; }

    [[nodiscard]] sim::Weapon hovered_weapon() const { return hovered_weapon_; }

    [[nodiscard]] bool may_choose() const { return may_choose_; }

    [[nodiscard]] bool stale() const { return stale_; }

    [[nodiscard]] std::int32_t slide() const { return slide_; }

    [[nodiscard]] std::int32_t slide_target() const { return slide_target_; }

    [[nodiscard]] FocusHandle place() const { return place_; }

    // The picture's redraws since the last take, in order; a grid redrawn
    // drops the ones before it, which it draws over.
    [[nodiscard]] std::vector<PanelRedraw> take_redraws() { return std::exchange(redraws_, {}); }

    // The cell under a pixel of the panel, the alliances' row below the grid
    // when there is one.
    [[nodiscard]] PanelCell cell_at(std::int32_t x, std::int32_t y) const;
    // A cell's middle, 16.16.
    [[nodiscard]] std::array<std::int32_t, 2> cell_center(PanelCell cell) const;
    // The alliance under the cursor's row: its index, -1 past the last, -2 off
    // the row.
    [[nodiscard]] std::int32_t alliance_under_cursor() const;

    // The weapon under the cursor, its group and column; NONE and 0 off the
    // grid.
    struct Hovered {
        sim::Weapon weapon = sim::Weapon::NONE;
        std::int32_t group = 0;
        std::int32_t column = 0;
        friend bool operator==(const Hovered&, const Hovered&) = default;
    };

    [[nodiscard]] Hovered hovered() const;
    // Its team may choose, from its own alliance's weapons.
    [[nodiscard]] bool matches_own_alliance(const sim::MatchState& match) const;

    // Whether the match has crafting on and this machine plays it, so the
    // panel has its two tabs.
    [[nodiscard]] bool crafting() const { return crafting_; }

    // The tab shown, Weapons each time the panel opens, and the crafting one as
    // it was laid out when it was shown last.
    [[nodiscard]] PanelTab tab() const { return tab_; }

    [[nodiscard]] const CraftingTab& crafting_tab() const { return crafting_tab_; }

    // The cell under the cursor; NO_CELL between two of the crafting tab's.
    [[nodiscard]] PanelCell hovered_cell() const { return hovered_cell_; }

    // The weapon under the cursor cannot be chosen.
    [[nodiscard]] bool unusable(const sim::MatchState& match, sim::Weapon weapon) const;

    // The team the panel is for (0 for none), and its alliance as the one
    // shown.
    void set_team(const sim::MatchState& match, std::int32_t team);

    void clear_team() { team_ = 0; }

    // The alliance shown, by its group: a spectator's turn's team's.
    void show_alliance(std::int32_t alliance) { alliance_index_ = alliance; }

    // Picked from the alliances' row.
    void choose_alliance(std::int32_t index);
    // Worked out each displayed frame by its team (on message DISPLAY_FRAME).
    void set_may_choose(bool may_choose, bool has_display);

    void mark_stale() { stale_ = true; }

    // Open, with the pointer's place at 4.
    void open_panel(FocusStack& pointer_stack);
    // Closed, its place given up.
    void close(FocusStack& pointer_stack);
    // The pointer's motion, 16.16, waiting for the next move.
    void push_motion(std::int32_t dx, std::int32_t dy);
    // The waiting motion moves the cursor.
    void apply_motion();
    // The cursor, kept on the panel, and the cell under it.
    void move_cursor(std::int32_t x, std::int32_t y);

    // A front end's own panel, which WA.exe has no counterpart of: the
    // cursor put on a cell's middle (an alliance's on the alliances' row),
    // and the weapon there found at once.
    void point_at(PanelCell cell);
    // The cursor a cell over along the filled cells (the alliances' row
    // below the last row), past the empty ones between two of a row, from the
    // first cell when it is on none; held at the ends.
    void step(std::int32_t columns, std::int32_t rows);

    // The cell pointed at picked at the panel's next turn, as the pointer's
    // first button would (process_panel); taken once. Asked while the panel
    // is shut, or before it opens or shuts, it is dropped.
    void ask_pick() { pick_asked_ = true; }

    [[nodiscard]] bool take_pick() { return std::exchange(pick_asked_, false); }

    // What a front end's own panel's controls ask of it: its lit cell moved,
    // the tab changed, and in a match with crafting on a pick, by them or with
    // `clicked` by the pointer, of a tab or on the crafting tab. What to play
    // for it; nothing where the pick is still to be answered.
    [[nodiscard]] std::optional<PanelCue> press(const sim::MatchState& match, const PanelPresses& presses,
                                                bool clicked);

    // The order a pick of one of the crafting tab's buttons gave, for the
    // match; taken once.
    [[nodiscard]] std::optional<sim::CraftOrder> take_order() { return std::exchange(order_, std::nullopt); }

    // Whether an order is still on its way to the shown bench, which takes no
    // other until then: the front end's, each frame.
    void set_order_waits(bool waits) { order_waits_ = waits; }

    [[nodiscard]] bool order_waits() const { return order_waits_ || order_.has_value(); }

    // The panel shut at its next turn, as the pointer's second button would:
    // a click off a front end's own panel. Taken and dropped as ask_pick.
    void ask_close() { close_asked_ = true; }

    [[nodiscard]] bool take_close() { return std::exchange(close_asked_, false); }

    // The grid and the cursor's place: rebuilt from the alliance's weapons, the
    // cursor kept on the weapon it was on, or its row.
    void rebuild(const sim::MatchState& match, std::int32_t player, bool playback);
    // The slide eased by `step`; while open the grid rebuilt if stale, the
    // weapon under the cursor found, and the waiting motion moved.
    void update(const sim::MatchState& match, std::int32_t player, bool playback, std::int32_t step);

    friend bool operator==(const WeaponPanel&, const WeaponPanel&) = default;

private:
    // Puts a Bait & Tackle match's own kinds into the grid with WA's rows in
    // it, and counts the rows and columns they add.
    void place_own_kinds(std::span<const sim::Weapon> own, std::int32_t most_rows, std::int32_t& rows,
                         std::int32_t& columns);
    // What the panel keeps under its last line: the alliances' row, or the edge.
    [[nodiscard]] std::int32_t below() const;
    // The other tab, shown at the panel's next refresh, with the cursor on its
    // tab or, `into` it, on the first cell that matters there.
    void show_tab(PanelTab tab, bool into);
    // The crafting tab laid out, and the cursor kept where it was or, just
    // shown, put on it.
    void rebuild_crafting(const sim::MatchState& match, std::int32_t player);
    // The cursor on the tab just shown.
    void enter_tab();
    // A pick on the crafting tab; one of a control's (`steps`) moves the
    // cursor on to what is chosen next.
    [[nodiscard]] PanelCue pick_crafting(const sim::MatchState& match, bool steps);
    [[nodiscard]] sim::CraftOrder order_of(std::int32_t button) const;

    std::int32_t alliance_index_ = 0;
    std::array<std::int32_t, MAX_ALLIANCES> active_{};
    std::int32_t active_count_ = 0;
    std::int32_t pending_x_ = 0;
    std::int32_t pending_y_ = 0;
    std::int32_t width_ = 0;
    std::int32_t height_ = 0;
    PanelCell hovered_cell_{.column = -1, .row = -1};
    std::int32_t cursor_x_ = 0;
    std::int32_t cursor_y_ = 0;
    std::int32_t grid_x_ = 0;
    std::int32_t grid_y_ = 0;
    std::int32_t line_height_ = 0;
    WeaponGrid grid_;
    FocusHandle place_;
    sim::Weapon hovered_weapon_ = sim::Weapon::NONE;
    bool multiple_alliances_ = false;
    std::int32_t team_ = 0;
    bool stale_ = false;
    bool may_choose_ = false;
    std::int32_t slide_ = 0;
    std::int32_t slide_target_ = 0;
    bool open_ = false;
    std::vector<PanelRedraw> redraws_;
    bool pick_asked_ = false;
    bool close_asked_ = false;
    // The next order of the shown alliance's bench as the grid was built.
    std::optional<std::int32_t> orders_seen_;
    bool crafting_ = false;
    PanelTab tab_ = PanelTab::WEAPONS;
    PanelTab tab_wanted_ = PanelTab::WEAPONS;
    bool into_tab_ = false;
    CraftingTab crafting_tab_;
    std::optional<sim::CraftOrder> order_;
    bool order_waits_ = false;
};

}  // namespace wh::controls
