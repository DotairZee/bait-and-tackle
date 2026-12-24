// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/ids/weapon.hh>

#include <support/input_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

using namespace wh::controls;
using wh::controls::testing::InputMatch;
namespace sim = wh::sim;

namespace {

constexpr std::int32_t PIXEL = 0x10000;
constexpr std::int32_t LINE_HEIGHT = 10;
constexpr auto BAZOOKA = sim::Weapon::BAZOOKA;
constexpr auto HOMING = sim::Weapon::HOMING_MISSILE;
constexpr auto GRENADE = sim::Weapon::GRENADE;
constexpr auto TELEPORT = sim::Weapon::TELEPORT;
constexpr auto SELECT_WORM = sim::Weapon::SELECT_WORM;

// Team 1's alliance (0) stocked with `kind`, in function-key group `group`.
void stock(InputMatch& match, sim::Weapon kind, std::int32_t group, std::int32_t alliance = 0) {
    match.state.setup.weapons[static_cast<std::size_t>(kind)].hotkey_group = group;
    match.state.data.teams.inventories[static_cast<std::size_t>(alliance)].counts[static_cast<std::size_t>(kind)] = 1;
}

// A panel of player 0's, its team 1, the grid built from the stock.
WeaponPanel built(InputMatch& match) {
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.set_team(match.state, 1);
    panel.rebuild(match.state, 0, false);
    return panel;
}

}  // namespace

TEST_CASE("the panel shows the alliances its player has a team in, and every one in a recording") {
    InputMatch match(3);
    match.state.settings.roster[2].player = 0;
    match.state.settings.logic_version = 51;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    CHECK(panel.alliance_index() == 0);
    CHECK(panel.active_count() == 2);
    CHECK(panel.active_alliance(1) == 2);
    CHECK(panel.active_alliance(11) == -1);
    CHECK(panel.active_alliance(-1) == -1);
    CHECK(panel.multiple_alliances());
    CHECK(panel.stale());
    // Before logic version 51 one row of alliances is never shown.
    match.state.settings.logic_version = 50;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    CHECK_FALSE(panel.multiple_alliances());
    // A player without a team sees none.
    panel.start(match.state, 9, false, LINE_HEIGHT);
    CHECK(panel.alliance_index() == -1);
    CHECK(panel.active_count() == 0);
    // A recording shows them all.
    panel.start(match.state, 9, true, LINE_HEIGHT);
    CHECK(panel.alliance_index() == 0);
    CHECK(panel.active_count() == 3);
    CHECK(panel.multiple_alliances());
    match.state.settings.alliance_count = 1;
    panel.start(match.state, 9, true, LINE_HEIGHT);
    CHECK_FALSE(panel.multiple_alliances());
    // Never more than the ten it has room for.
    match.state.settings.alliance_count = 12;
    panel.start(match.state, 9, true, LINE_HEIGHT);
    CHECK(panel.active_count() == 10);
    CHECK(panel.active_alliance(9) == 9);
}

TEST_CASE("a roster alliance past the ten is not shown") {
    InputMatch match(2);
    match.state.settings.roster[1].player = 0;
    match.state.settings.roster[1].alliance = 10;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    CHECK(panel.active_count() == 1);
}

TEST_CASE("the grid has a row for each group the alliance has a weapon in, five a row, in kind order") {
    InputMatch match;
    stock(match, HOMING, 1);
    stock(match, BAZOOKA, 1);
    stock(match, GRENADE, 3);

    for (std::int32_t kind = 20; kind < 27; ++kind) {
        stock(match, sim::weapon_kind(kind), 5);
    }

    const WeaponPanel panel = built(match);
    const WeaponGrid& grid = panel.grid();
    CHECK(grid.column_count == 5);
    CHECK(grid.row_count == 3);
    CHECK(grid.row_groups[0] == 1);
    CHECK(grid.cells[0][0] == BAZOOKA);
    CHECK(grid.cells[0][1] == HOMING);
    CHECK(grid.cells[1][0] == GRENADE);
    CHECK(grid.row_groups[2] == 5);
    CHECK(grid.cells[2][4] == sim::Weapon::SUPER_SHEEP);
    CHECK(panel.width() == 177);
    CHECK(panel.height() == LINE_HEIGHT + 3 * 29 + 6);
}

TEST_CASE("a weapon held back by its delay is shown only before logic version 406") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    match.state.data.teams.inventories[0].flags[static_cast<std::size_t>(BAZOOKA)] = -2;
    CHECK(built(match).grid().row_count == 0);
    match.state.settings.logic_version = 405;
    CHECK(built(match).grid().row_count == 1);
    match.state.settings.logic_version = InputMatch::VERSION;
    match.state.data.teams.inventories[0].flags[static_cast<std::size_t>(BAZOOKA)] = -1;
    CHECK(built(match).grid().row_count == 1);
}

TEST_CASE("the grid is empty for an alliance its player has no team in, but not for a spectator of a recording") {
    InputMatch match(2);
    stock(match, BAZOOKA, 1, 1);
    WeaponPanel panel;
    panel.start(match.state, 12, true, LINE_HEIGHT);
    panel.choose_alliance(1);
    panel.rebuild(match.state, 0, true);
    CHECK(panel.grid().row_count == 0);
    panel.rebuild(match.state, 12, true);
    CHECK(panel.grid().row_count == 1);
}

TEST_CASE("an alliance shown past the match's alliances leaves thirteen empty rows") {
    InputMatch match(2);
    stock(match, BAZOOKA, 1);
    WeaponPanel panel;
    panel.start(match.state, 0, true, LINE_HEIGHT);
    match.state.settings.alliance_count = 1;
    panel.rebuild(match.state, 0, true);
    CHECK(panel.grid().row_count == 13);
    CHECK(panel.grid().row_groups[12] == 12);
    CHECK(panel.grid().cells[0][0] == sim::Weapon::NONE);
    // The keys go to the first cell of a row with none filled.
    panel.point_at({.column = 2, .row = 0});
    REQUIRE(panel.hovered_cell() == PanelCell{.column = 2, .row = 0});
    panel.step(1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 0, .row = 0});
}

TEST_CASE("cells by the panel's pixels, held to the grid, and the alliances' row below it") {
    InputMatch match(2);
    match.state.settings.roster[1].player = 0;
    stock(match, BAZOOKA, 1);
    stock(match, GRENADE, 2);
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.rebuild(match.state, 0, false);
    CHECK(panel.cell_at(33 + 29 + 5, 3 + 29 + 5) == PanelCell{.column = 1, .row = 1});
    CHECK(panel.cell_at(-100, -100) == PanelCell{.column = 0, .row = 0});
    CHECK(panel.cell_at(1000, 40) == PanelCell{.column = 4, .row = 1});
    // The alliances' row, its columns 0..5.
    const std::int32_t bottom = panel.height() - 1;
    CHECK(panel.cell_at(30, bottom) == PanelCell{.column = 1, .row = 16});
    CHECK(panel.cell_at(-200, bottom) == PanelCell{.column = 0, .row = 16});
    CHECK(panel.cell_at(1000, bottom) == PanelCell{.column = 5, .row = 16});
    CHECK(panel.cell_center({.column = 1, .row = 1}) == std::array{(33 + 29 + 18) * PIXEL, (29 + 25) * PIXEL});
    CHECK(panel.cell_center({.column = -1, .row = 9}) == std::array{(33 + 18) * PIXEL, (29 + 25) * PIXEL});
    CHECK(panel.cell_center({.column = 9, .row = -2}) == std::array{(33 + 4 * 29 + 18) * PIXEL, 25 * PIXEL});
}

TEST_CASE("ten alliances' cells are narrower, so each is under the cursor in the six's width") {
    InputMatch match(2);
    match.state.settings.alliance_count = 6;
    stock(match, BAZOOKA, 1);
    WeaponPanel panel;
    panel.start(match.state, sim::SPECTATOR_PLAYER, true, LINE_HEIGHT);
    CHECK(panel.tab_pitch() == 29);
    match.state.settings.alliance_count = 10;
    panel.start(match.state, sim::SPECTATOR_PLAYER, true, LINE_HEIGHT);
    CHECK(panel.tab_pitch() == 17);
    panel.rebuild(match.state, sim::SPECTATOR_PLAYER, true);

    for (std::int32_t alliance = 0; alliance < 10; ++alliance) {
        panel.point_at({.column = alliance, .row = WeaponPanel::ALLIANCE_ROW});
        CHECK(panel.hovered_cell() == PanelCell{.column = alliance, .row = WeaponPanel::ALLIANCE_ROW});
        CHECK(panel.alliance_under_cursor() == alliance);
    }
}

TEST_CASE("the alliance under the cursor, and the weapon") {
    InputMatch match(3);
    match.state.settings.roster[1].player = 0;
    stock(match, BAZOOKA, 1);
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    CHECK(panel.alliance_under_cursor() == -2);
    CHECK(panel.hovered() == WeaponPanel::Hovered{});
    panel.rebuild(match.state, 0, false);
    panel.move_cursor(40 * PIXEL, 10 * PIXEL);
    CHECK(panel.alliance_under_cursor() == -2);
    CHECK(panel.hovered() == WeaponPanel::Hovered{.weapon = BAZOOKA, .group = 1, .column = 0});
    panel.move_cursor(5 * PIXEL, (panel.height() - 1) * PIXEL);
    CHECK(panel.alliance_under_cursor() == 0);
    CHECK(panel.hovered() == WeaponPanel::Hovered{});
    panel.move_cursor(150 * PIXEL, (panel.height() - 1) * PIXEL);
    CHECK(panel.alliance_under_cursor() == -1);
    // Without the row it is a grid row.
    match.state.settings.logic_version = 50;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.rebuild(match.state, 0, false);
    panel.move_cursor(40 * PIXEL, (panel.height() - 1) * PIXEL);
    CHECK(panel.alliance_under_cursor() == -2);
}

TEST_CASE("the cursor stays on the panel, and the cell under it is kept") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    WeaponPanel panel = built(match);
    panel.move_cursor(-5, -5);
    CHECK(panel.cursor_x() == 0);
    CHECK(panel.cursor_y() == 0);
    panel.move_cursor(1000 * PIXEL, 1000 * PIXEL);
    CHECK(panel.cursor_x() == panel.width() * PIXEL);
    CHECK(panel.cursor_y() == panel.height() * PIXEL);
    CHECK(panel.hovered_cell() == PanelCell{.column = 4, .row = 0});
    // The pointer's motion waits for the next move.
    panel.push_motion(-100 * PIXEL, 0);
    panel.push_motion(0, -10 * PIXEL);
    panel.apply_motion();
    CHECK(panel.cursor_x() == (panel.width() - 100) * PIXEL);
    CHECK(panel.cursor_y() == (panel.height() - 10) * PIXEL);
    panel.apply_motion();
    CHECK(panel.cursor_x() == (panel.width() - 100) * PIXEL);
    panel.push_motion(0, -5 * PIXEL);
    panel.apply_motion();
    CHECK(panel.cursor_y() == (panel.height() - 15) * PIXEL);
    // The sum wraps as WA.exe's add does: past the 32 bits it is negative,
    // and the cursor goes to the left edge.
    panel.move_cursor(panel.width() * PIXEL, 0);
    panel.push_motion(std::numeric_limits<std::int32_t>::max(), 0);
    panel.apply_motion();
    CHECK(panel.cursor_x() == 0);
}

TEST_CASE("the picture is redrawn as WA.exe redraws it: the grid, then each cell the cursor leaves and enters") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    stock(match, HOMING, 1);
    WeaponPanel panel = built(match);
    // The grid drawn, then the cursor's cell found again over it.
    const std::vector<PanelRedraw> rebuilt = panel.take_redraws();
    REQUIRE_FALSE(rebuilt.empty());
    CHECK(rebuilt.front() == PanelRedraw{GridRedrawn{}});
    CHECK(panel.take_redraws().empty());
    const auto first = panel.cell_center({.column = 0, .row = 0});
    const auto second = panel.cell_center({.column = 1, .row = 0});
    panel.move_cursor(first[0], first[1]);
    static_cast<void>(panel.take_redraws());
    // Within the cell: nothing.
    panel.move_cursor(first[0] + PIXEL, first[1]);
    CHECK(panel.take_redraws().empty());
    panel.move_cursor(second[0], second[1]);
    CHECK(panel.take_redraws() ==
          std::vector<PanelRedraw>{CellRedrawn{.cell = {.column = 0, .row = 0}, .hovered = false},
                                   CellRedrawn{.cell = {.column = 1, .row = 0}, .hovered = true},
                                   NameLineRedrawn{.cell = {.column = 1, .row = 0}}});
    // A grid redrawn drops what came before it.
    panel.move_cursor(first[0], first[1]);
    panel.rebuild(match.state, 0, false);
    const std::vector<PanelRedraw> again = panel.take_redraws();
    REQUIRE_FALSE(again.empty());
    CHECK(again.front() == PanelRedraw{GridRedrawn{}});
    CHECK(again.back() == PanelRedraw{NameLineRedrawn{.cell = {.column = 0, .row = 0}}});
}

TEST_CASE("its team's own alliance, while it may choose") {
    InputMatch match(2);
    match.state.settings.roster[1].player = 0;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    CHECK_FALSE(panel.matches_own_alliance(match.state));
    panel.set_may_choose(true, true);
    CHECK_FALSE(panel.matches_own_alliance(match.state));
    panel.set_team(match.state, 1);
    CHECK(panel.matches_own_alliance(match.state));
    panel.choose_alliance(1);
    CHECK_FALSE(panel.matches_own_alliance(match.state));
    // The team's alliance shown again.
    panel.set_team(match.state, 1);
    CHECK(panel.alliance_index() == 0);
    panel.clear_team();
    CHECK(panel.team() == 0);
    panel.set_team(match.state, 0);
    CHECK(panel.team() == 0);
    // A team whose alliance is not shown leaves the panel as it is.
    match.state.settings.roster[1].alliance = 5;
    panel.set_team(match.state, 2);
    CHECK(panel.alliance_index() == 0);
    panel.show_alliance(1);
    CHECK(panel.alliance_index() == 1);
}

TEST_CASE("a change in whether the team may choose refreshes the grid where there is a display") {
    InputMatch match;
    FocusStack pointer;
    WeaponPanel panel = built(match);
    panel.open_panel(pointer);
    panel.update(match.state, 0, false, 0);
    REQUIRE_FALSE(panel.stale());
    panel.set_may_choose(false, true);
    CHECK_FALSE(panel.stale());
    panel.set_may_choose(true, false);
    CHECK_FALSE(panel.stale());
    panel.set_may_choose(false, true);
    CHECK(panel.stale());
}

TEST_CASE("weapons that cannot be chosen") {
    InputMatch match;
    match.state.data.teams.teams[0].active_worm = 1;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    CHECK_FALSE(panel.unusable(match.state, BAZOOKA));
    match.state.data.teams.inventories[0].flags[static_cast<std::size_t>(BAZOOKA)] = 1;
    CHECK(panel.unusable(match.state, BAZOOKA));
    // The kinds from 67 on.
    CHECK(panel.unusable(match.state, sim::Weapon::DAMAGEX2));
    CHECK(panel.unusable(match.state, sim::Weapon::CRATE_SHOWER));
    panel.set_team(match.state, 1);
    CHECK_FALSE(panel.unusable(match.state, GRENADE));
    // The Select Worm with one worm, and with two.
    CHECK(panel.unusable(match.state, SELECT_WORM));
    match.state.data.teams.teams[0].worm_count = 2;
    match.state.data.teams.teams[0].worms[1].health = 5;
    CHECK_FALSE(panel.unusable(match.state, SELECT_WORM));
    // A worm waiting to be placed takes only the Teleport.
    match.record().control_state = sim::WormState::AWAITING_SPAWN;
    CHECK(panel.unusable(match.state, GRENADE));
    CHECK_FALSE(panel.unusable(match.state, TELEPORT));
    match.state.data.teams.teams[0].active_worm = 0;
    CHECK(panel.unusable(match.state, GRENADE));
}

TEST_CASE("before logic version 29 a utility in use cannot be chosen again") {
    InputMatch match;
    match.state.data.teams.teams[0].active_worm = 1;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.set_team(match.state, 1);
    constexpr auto UTILITY = sim::Weapon::FREEZE;
    sim::WeaponDef& definition = match.state.setup.weapons[static_cast<std::size_t>(UTILITY)];
    definition.aim_style = sim::AimStyle::IN_PLACE;
    definition.type = std::to_underlying(sim::InPlaceType::UTILITY);
    definition.parameter = 3;
    match.state.data.teams.teams[0].flags = 1U << 3U;
    CHECK_FALSE(panel.unusable(match.state, UTILITY));
    match.state.settings.logic_version = 28;
    CHECK(panel.unusable(match.state, UTILITY));
    match.state.data.teams.teams[0].flags = 0;
    CHECK_FALSE(panel.unusable(match.state, UTILITY));
    definition.type = 0;
    match.state.data.teams.teams[0].flags = 1U << 3U;
    CHECK_FALSE(panel.unusable(match.state, UTILITY));
    definition.aim_style = sim::AimStyle::AIMED;
    CHECK_FALSE(panel.unusable(match.state, UTILITY));
}

TEST_CASE("the panel opens with the pointer's place at 4, and closes giving it up") {
    FocusStack pointer;
    WeaponPanel panel;
    panel.open_panel(pointer);
    CHECK(panel.open());
    CHECK(panel.place().held());
    CHECK(panel.slide_target() == PIXEL);
    const FocusHandle place = panel.place();
    panel.open_panel(pointer);
    CHECK(panel.place() == place);
    panel.close(pointer);
    CHECK_FALSE(panel.open());
    CHECK_FALSE(panel.place().held());
    CHECK(panel.slide_target() == 0);
}

TEST_CASE("the slide eases toward its target by the frame's step") {
    InputMatch match;
    FocusStack pointer;
    WeaponPanel panel = built(match);
    panel.open_panel(pointer);
    panel.update(match.state, 0, false, PIXEL / 4);
    CHECK(panel.slide() == PIXEL / 4);
    panel.update(match.state, 0, false, PIXEL);
    CHECK(panel.slide() == PIXEL);
    panel.close(pointer);
    panel.update(match.state, 0, false, PIXEL / 4);
    CHECK(panel.slide() == 3 * PIXEL / 4);
}

TEST_CASE("an open panel refreshes when stale and finds the weapon under the cursor, unless it cannot be chosen") {
    InputMatch match;
    match.state.data.teams.teams[0].active_worm = 1;
    stock(match, BAZOOKA, 1);
    FocusStack pointer;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.set_team(match.state, 1);
    panel.update(match.state, 0, false, 0);
    CHECK(panel.stale());
    panel.open_panel(pointer);
    panel.update(match.state, 0, false, 0);
    CHECK_FALSE(panel.stale());
    // Opened over nothing, the refresh moves the cursor past the row's
    // weapons.
    CHECK(panel.hovered_weapon() == sim::Weapon::NONE);
    panel.move_cursor(40 * PIXEL, 10 * PIXEL);
    panel.update(match.state, 0, false, 0);
    CHECK(panel.hovered_weapon() == BAZOOKA);
    match.state.data.teams.inventories[0].flags[static_cast<std::size_t>(BAZOOKA)] = -1;
    panel.update(match.state, 0, false, 0);
    CHECK(panel.hovered_weapon() == sim::Weapon::NONE);
    panel.move_cursor(170 * PIXEL, 10 * PIXEL);
    panel.update(match.state, 0, false, 0);
    CHECK(panel.hovered_weapon() == sim::Weapon::NONE);
}

TEST_CASE("a refreshed grid keeps the cursor on its weapon") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    stock(match, HOMING, 1);
    stock(match, GRENADE, 3);
    WeaponPanel panel = built(match);
    // Over the homing missile, a little right and below the middle.
    const auto middle = panel.cell_center({.column = 1, .row = 0});
    panel.move_cursor(middle[0] + 2 * PIXEL, middle[1] + 3 * PIXEL);
    // The bazooka gone, the homing missile is first in its row.
    match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(BAZOOKA)] = 0;
    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered() == WeaponPanel::Hovered{.weapon = HOMING, .group = 1, .column = 0});
    const auto now = panel.cell_center({.column = 0, .row = 0});
    CHECK(panel.cursor_x() == now[0] + 2 * PIXEL);
    CHECK(panel.cursor_y() == now[1] + 3 * PIXEL);
}

TEST_CASE("a refreshed grid finds the cursor's weapon past the rows before its group's") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    stock(match, GRENADE, 3);
    WeaponPanel panel = built(match);
    panel.move_cursor(panel.cell_center({.column = 0, .row = 1})[0], panel.cell_center({.column = 0, .row = 1})[1]);
    stock(match, HOMING, 2);
    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered() == WeaponPanel::Hovered{.weapon = GRENADE, .group = 3, .column = 0});
    // Its group gone, and every row before it: the last row.
    match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(GRENADE)] = 0;
    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered_cell().row == 1);
}

TEST_CASE("a refreshed grid without the cursor's weapon keeps its row, past the weapons in it") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    stock(match, HOMING, 1);
    stock(match, GRENADE, 3);
    WeaponPanel panel = built(match);
    panel.move_cursor(panel.cell_center({.column = 1, .row = 0})[0], panel.cell_center({.column = 1, .row = 0})[1]);
    SECTION("the weapon gone from its row") {
        match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(HOMING)] = 0;
        panel.rebuild(match.state, 0, false);
        // Its column, empty now.
        CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = 0});
        CHECK(panel.cursor_x() == panel.cell_center({.column = 1, .row = 0})[0]);
    }

    SECTION("the row gone: the next row, at its top") {
        match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(HOMING)] = 0;
        match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(BAZOOKA)] = 0;
        panel.rebuild(match.state, 0, false);
        CHECK(panel.hovered_cell().row == 0);
        CHECK(panel.cursor_y() == panel.cell_center({.column = 0, .row = 0})[1] - 22 * PIXEL);
    }

    SECTION("every row gone") {
        match.state.data.teams.inventories[0].counts = {};
        panel.rebuild(match.state, 0, false);
        CHECK(panel.grid().row_count == 0);
    }

    SECTION("a full row: to its last column") {
        for (std::int32_t kind = 20; kind < 24; ++kind) {
            stock(match, sim::weapon_kind(kind), 1);
        }

        match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(HOMING)] = 0;
        panel.rebuild(match.state, 0, false);
        CHECK(panel.hovered_cell() == PanelCell{.column = 4, .row = 0});
    }
}

TEST_CASE("a refreshed grid keeps the cursor below the rows, and on the alliances' row") {
    InputMatch match(2);
    match.state.settings.roster[1].player = 0;
    stock(match, BAZOOKA, 1);
    WeaponPanel panel = built(match);
    // Off the weapons, below the row.
    panel.move_cursor(40 * PIXEL, 33 * PIXEL);
    panel.rebuild(match.state, 0, false);
    // WA.exe's offset below the rows lands a pixel lower.
    CHECK(panel.cursor_y() == 34 * PIXEL);
    // On the alliances' row it stays the same distance from the bottom.
    panel.move_cursor(40 * PIXEL, (panel.height() - 3) * PIXEL);
    stock(match, GRENADE, 3);
    panel.rebuild(match.state, 0, false);
    CHECK(panel.cursor_y() == (panel.height() - 3) * PIXEL);
}

TEST_CASE("a front end points the cursor at a cell's middle, or an alliance's, and its weapon is found at once") {
    InputMatch match(2);
    match.state.settings.roster[1].player = 0;
    stock(match, BAZOOKA, 1);
    stock(match, HOMING, 1);
    stock(match, GRENADE, 2);
    WeaponPanel panel = built(match);
    panel.point_at({.column = 1, .row = 0});
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = 0});
    CHECK(panel.hovered_weapon() == HOMING);
    CHECK(panel.cursor_x() == panel.cell_center({.column = 1, .row = 0})[0]);
    panel.point_at({.column = 1, .row = WeaponPanel::ALLIANCE_ROW});
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = WeaponPanel::ALLIANCE_ROW});
    CHECK(panel.alliance_under_cursor() == 1);
    CHECK(panel.hovered_weapon() == sim::Weapon::NONE);
    panel.point_at({.column = 0, .row = WeaponPanel::ALLIANCE_ROW});
    CHECK(panel.alliance_under_cursor() == 0);
    // Without the alliances' row, that row is held to the grid's last.
    match.state.settings.logic_version = 50;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.rebuild(match.state, 0, false);
    panel.point_at({.column = 0, .row = WeaponPanel::ALLIANCE_ROW});
    CHECK(panel.hovered_cell() == PanelCell{.column = 0, .row = 1});
    CHECK(panel.hovered_weapon() == GRENADE);
}

TEST_CASE("the keys step the cursor along the filled cells, the alliances' row last, held at the ends") {
    InputMatch match(2);
    match.state.settings.roster[1].player = 0;
    stock(match, BAZOOKA, 1);
    stock(match, HOMING, 1);
    stock(match, GRENADE, 2);
    // From no cell, the first: before the grid is built, the alliances'.
    WeaponPanel unbuilt;
    unbuilt.start(match.state, 0, false, LINE_HEIGHT);
    unbuilt.step(1, 1);
    CHECK(unbuilt.hovered_cell().row == WeaponPanel::ALLIANCE_ROW);
    WeaponPanel panel = built(match);
    panel.point_at({.column = 0, .row = 0});
    panel.step(1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = 0});
    // Held to the row's weapons.
    panel.step(1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = 0});
    // Down to a shorter row, the column held to it.
    panel.step(0, 1);
    CHECK(panel.hovered_cell() == PanelCell{.column = 0, .row = 1});
    CHECK(panel.hovered_weapon() == GRENADE);
    // The alliances' row, two alliances.
    panel.step(1, 1);
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = WeaponPanel::ALLIANCE_ROW});
    panel.step(5, 3);
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = WeaponPanel::ALLIANCE_ROW});
    panel.step(-9, -9);
    CHECK(panel.hovered_cell() == PanelCell{.column = 0, .row = 0});
    // Nothing to step over.
    WeaponPanel empty;
    empty.step(1, 0);
    CHECK(empty.hovered_cell() == PanelCell{.column = -1, .row = -1});
}

TEST_CASE("a pick asked for is taken once") {
    WeaponPanel panel;
    CHECK_FALSE(panel.take_pick());
    panel.ask_pick();
    CHECK(panel.take_pick());
    CHECK_FALSE(panel.take_pick());
}

TEST_CASE("a Bait & Tackle match's own kinds fill rows of their own below WA's, five a row", "[bt weapons]") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    const std::array bt_kinds{sim::Weapon::HOMING_CLUSTER_BOMB, sim::Weapon::CLONED_SHEEP, sim::Weapon::BOOMERANG,
                              sim::Weapon::STICKY_GRENADE,      sim::Weapon::SENTRY_GUN,   sim::Weapon::BUFFALO_OF_LIES,
                              sim::Weapon::BLACK_HOLE_GRENADE};
    for (const sim::Weapon kind : bt_kinds) {
        match.state.bt.inventories[0].counts[wh::ids::bt_weapon_index(kind)] = 1;
    }

    // A WA match shows none of them.
    CHECK(built(match).grid().row_count == 1);

    match.state.setup.bt.on = true;
    const WeaponPanel panel = built(match);
    const WeaponGrid& grid = panel.grid();
    REQUIRE(grid.row_count == 3);
    CHECK(grid.row_groups[1] == WeaponGrid::BT_GROUP);
    CHECK(grid.row_groups[2] == WeaponGrid::BT_GROUP);
    CHECK(grid.cells[1][0] == sim::Weapon::HOMING_CLUSTER_BOMB);
    CHECK(grid.cells[1][4] == sim::Weapon::SENTRY_GUN);
    CHECK(grid.cells[2][0] == sim::Weapon::BUFFALO_OF_LIES);
    CHECK(grid.cells[2][1] == sim::Weapon::BLACK_HOLE_GRENADE);
    CHECK(grid.cells[2][2] == sim::Weapon::NONE);
    CHECK(panel.height() == LINE_HEIGHT + 3 * 29 + 6);

    // Five fill one row, and one held back by its delay is shown only before
    // logic version 406.
    match.state.bt.inventories[0].counts[wh::ids::bt_weapon_index(sim::Weapon::BUFFALO_OF_LIES)] = 0;
    match.state.bt.inventories[0].delays[wh::ids::bt_weapon_index(sim::Weapon::BLACK_HOLE_GRENADE)] = -2;
    CHECK(built(match).grid().row_count == 2);
    match.state.settings.logic_version = 405;
    CHECK(built(match).grid().row_count == 3);
}

TEST_CASE("the Bait & Tackle kinds two rows don't hold stand beside WA's rows", "[bt weapons]") {
    InputMatch match;
    for (std::int32_t kind = 1; kind <= 6; ++kind) {
        stock(match, sim::weapon_kind(kind), 1);
    }

    match.state.setup.bt.on = true;
    for (std::size_t kind = 0; kind < 10; ++kind) {
        match.state.bt.inventories[0].counts.at(kind) = 1;
    }

    const WeaponPanel narrow = built(match);
    CHECK(narrow.grid().column_count == 5);
    CHECK(narrow.grid().row_count == 3);
    CHECK(narrow.grid().own_column == 0);
    CHECK_FALSE(narrow.grid().beside(4));

    // Eleven in seven rows of two, WA's one row the first.
    match.state.bt.inventories[0].counts[10] = 1;
    WeaponPanel panel = built(match);
    CHECK(panel.grid().own_column == 5);
    CHECK(panel.grid().beside(5));
    CHECK_FALSE(panel.grid().beside(4));
    CHECK(panel.grid().column_count == 7);
    CHECK(panel.width() == narrow.width() + (2 * WeaponPanel::CELL_SIZE));
    REQUIRE(panel.grid().row_count == 6);
    CHECK(panel.grid().row_groups[0] == 1);
    CHECK(panel.grid().row_groups[1] == WeaponGrid::BT_GROUP);
    CHECK(panel.grid().cells[0][4] == sim::weapon_kind(5));
    CHECK(panel.grid().cells[0][5] == sim::weapon_kind(71));
    CHECK(panel.grid().cells[0][6] == sim::weapon_kind(72));
    CHECK(panel.grid().cells[1][0] == sim::Weapon::NONE);
    CHECK(panel.grid().cells[1][5] == sim::weapon_kind(73));
    CHECK(panel.grid().cells[5][5] == sim::Weapon::GAS_PUMP);
    CHECK(panel.grid().cells[5][6] == sim::Weapon::NONE);

    // The cursor steps from WA's to them, down and back, over empty cells.
    panel.point_at({.column = 4, .row = 0});
    panel.step(1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 0});
    CHECK(panel.hovered().group == WeaponGrid::BT_GROUP);
    panel.step(0, 1);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 1});
    panel.step(-1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 1});
    panel.point_at({.column = 2, .row = 1});
    panel.step(0, 1);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 2});

    // From an empty cell to the filled one before it, or after.
    panel.point_at({.column = 6, .row = 5});
    panel.step(-1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 5});
    panel.point_at({.column = 2, .row = 5});
    panel.step(1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 5});
}

TEST_CASE("every kind there is fits a screen 480 lines high", "[bt weapons]") {
    // The panel stands 24 above the bottom of the screen.
    constexpr std::int32_t MOST_HEIGHT = 480 - 24;
    constexpr std::int32_t FONT_LINE = 18;
    InputMatch match;
    match.state.setup.bt.on = true;
    match.state.setup.bt.crafting.on = true;
    match.state.bt.inventories[0].counts.fill(1);
    const auto panel_of = [&match] {
        WeaponPanel panel;
        panel.start(match.state, 0, false, FONT_LINE);
        panel.rebuild(match.state, 0, false);
        return panel;
    };

    constexpr auto KINDS = static_cast<std::int32_t>(wh::ids::BT_WEAPON_COUNT + wh::ids::CRAFTED_WEAPON_COUNT);
    const auto own_cells = [](const WeaponGrid& grid) {
        std::int32_t cells = 0;
        for (const auto& row : grid.cells) {
            cells += static_cast<std::int32_t>(std::ranges::count_if(row, wh::ids::bt_weapon));
        }

        return cells;
    };

    // With none of WA's, in as many columns as there are; and over all WA's rows.
    CHECK(panel_of().grid().column_count == WeaponGrid::MOST_COLUMNS);
    CHECK(own_cells(panel_of().grid()) == KINDS);
    CHECK(panel_of().height() <= MOST_HEIGHT);
    for (std::int32_t group = 0; group < static_cast<std::int32_t>(WeaponGrid::WA_ROWS); ++group) {
        stock(match, sim::weapon_kind(group + 1), group);
    }

    const WeaponPanel full = panel_of();
    CHECK(full.grid().row_count == static_cast<std::int32_t>(WeaponGrid::WA_ROWS));
    CHECK(own_cells(full.grid()) == KINDS);
    CHECK(full.height() <= MOST_HEIGHT);

    // One row below WA's thirteen fits; a second would not, so both stand beside.
    match.state.setup.bt.crafting.on = false;
    match.state.bt.inventories[0].counts.fill(0);
    std::ranges::fill(std::span(match.state.bt.inventories[0].counts).first(5), 1);
    CHECK(panel_of().grid().row_count == static_cast<std::int32_t>(WeaponGrid::WA_ROWS) + 1);
    CHECK(panel_of().grid().own_column == 0);
    CHECK(panel_of().height() <= MOST_HEIGHT);
    match.state.bt.inventories[0].counts[5] = 1;
    CHECK(panel_of().grid().row_count == static_cast<std::int32_t>(WeaponGrid::WA_ROWS));
    CHECK(panel_of().grid().column_count == WeaponGrid::COLUMNS + 1);
}

TEST_CASE("the cursor keeps its place beside WA's rows as the kinds there go", "[bt weapons]") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    match.state.setup.bt.on = true;
    std::ranges::fill(std::span(match.state.bt.inventories[0].counts).first(20), 1);
    WeaponPanel panel = built(match);
    REQUIRE(panel.grid().column_count == 8);
    // On the kind it was on, when one before it goes.
    panel.point_at({.column = 6, .row = 2});
    const sim::Weapon kind = panel.hovered_weapon();
    match.state.bt.inventories[0].counts[0] = 0;
    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered().weapon == kind);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 2});
    // In its cell, when its own does.
    match.state.bt.inventories[0].counts[wh::ids::bt_weapon_index(kind)] = 0;
    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered_cell() == PanelCell{.column = 5, .row = 2});
    // On WA's side past the weapons a row has, not into them.
    panel.point_at({.column = 0, .row = 0});
    match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(BAZOOKA)] = 0;
    for (std::int32_t other = 2; other <= 6; ++other) {
        stock(match, sim::weapon_kind(other), 1);
    }

    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered_cell() == PanelCell{.column = 4, .row = 0});
    // And off them once two rows hold them all.
    panel.point_at({.column = 7, .row = 0});
    REQUIRE(wh::ids::bt_weapon_index(panel.hovered_weapon()) == 3);
    std::ranges::fill(std::span(match.state.bt.inventories[0].counts).subspan(5), 0);
    match.state.bt.inventories[0].counts[3] = 0;
    panel.rebuild(match.state, 0, false);
    CHECK(panel.grid().own_column == 0);
    CHECK(panel.hovered_cell().row < panel.grid().row_count);
}

TEST_CASE("a Bait & Tackle kind waiting out its delay cannot be chosen", "[bt weapons]") {
    InputMatch match;
    match.state.setup.bt.on = true;
    match.state.data.teams.teams[0].active_worm = 1;
    WeaponPanel panel;
    panel.start(match.state, 0, false, LINE_HEIGHT);
    panel.set_team(match.state, 1);
    CHECK_FALSE(panel.unusable(match.state, sim::Weapon::SENTRY_GUN));
    match.state.bt.inventories[0].delays[wh::ids::bt_weapon_index(sim::Weapon::SENTRY_GUN)] = 2;
    CHECK(panel.unusable(match.state, sim::Weapon::SENTRY_GUN));
}

TEST_CASE("the open panel shows what a bench's order changed at once", "[crafting]") {
    InputMatch match;
    match.state.setup.bt.on = true;
    match.state.setup.bt.crafting.on = true;
    WeaponPanel panel = built(match);
    FocusStack stack;
    panel.open_panel(stack);
    panel.update(match.state, 0, false, 1);
    stock(match, BAZOOKA, 1);
    panel.update(match.state, 0, false, 1);
    CHECK_FALSE(panel.grid().cells[0][0] == sim::Weapon::BAZOOKA);
    ++match.state.bt.crafting.benches[0].next_order;
    panel.update(match.state, 0, false, 1);
    CHECK(panel.grid().cells[0][0] == sim::Weapon::BAZOOKA);
}

TEST_CASE("a match with crafting on has two tabs above the weapons, and one with it off none", "[crafting]") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    match.state.setup.bt.on = true;
    const WeaponPanel plain = built(match);
    CHECK_FALSE(plain.crafting());
    CHECK(plain.tab() == PanelTab::WEAPONS);
    match.state.setup.bt.crafting.on = true;
    WeaponPanel panel = built(match);
    CHECK(panel.crafting());
    CHECK(panel.height() == plain.height() + CraftingTab::TABS_HEIGHT);
    CHECK(panel.grid().cells[0][0] == BAZOOKA);

    // The cursor steps up onto them, along them and down again.
    panel.point_at({.column = 0, .row = 0});
    CHECK(panel.hovered_weapon() == BAZOOKA);
    panel.step(0, -1);
    CHECK(panel.hovered_cell() == PanelCell{.column = 0, .row = CraftingTab::TAB_ROW});
    CHECK(panel.hovered_weapon() == sim::Weapon::NONE);
    panel.step(1, 0);
    panel.step(1, 0);
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = CraftingTab::TAB_ROW});
    // Drawn anew, the panel leaves it there.
    panel.rebuild(match.state, 0, false);
    CHECK(panel.hovered_cell() == PanelCell{.column = 1, .row = CraftingTab::TAB_ROW});
    panel.step(0, 1);
    CHECK(panel.hovered_weapon() == BAZOOKA);
}

namespace {

// A crafting match's panel, open and up to date.
struct CraftingPanel : InputMatch {
    explicit CraftingPanel(std::int32_t teams = 1) : InputMatch(teams) {
        state.setup.bt.on = true;
        state.setup.bt.crafting.on = true;
        for (sim::CraftingBench& bench : state.bt.crafting.benches) {
            bench.parts = {20, 20, 20, 20};
        }

        // Its team has a worm to play, which most weapons ask for.
        state.data.teams.teams[0].active_worm = 1;
        stock(*this, BAZOOKA, 1);
        panel = built(*this);
        panel.open_panel(stack);
        update();
    }

    void update() { panel.update(state, 0, false, 1); }

    std::optional<PanelCue> press(const PanelPresses& presses, bool clicked = false) {
        const std::optional<PanelCue> cue = panel.press(state, presses, clicked);
        update();
        return cue;
    }

    std::optional<PanelCue> click(PanelCell cell) {
        panel.point_at(cell);
        return press({}, true);
    }

    [[nodiscard]] PanelCell cell_of(sim::Weapon kind) const {
        const std::vector<sim::Weapon>& bases = panel.crafting_tab().bases();
        const auto at = static_cast<std::int32_t>(std::ranges::find(bases, kind) - bases.begin());
        return {.column = at % CraftingTab::COLUMNS, .row = at / CraftingTab::COLUMNS};
    }

    WeaponPanel panel;
    FocusStack stack;
};

constexpr PanelPresses OTHER_TAB{.crafting = true};
constexpr PanelPresses PICK{.pick = true};
constexpr PanelCell WEAPONS_TAB{.column = 0, .row = CraftingTab::TAB_ROW};
constexpr PanelCell THE_CRAFTING_TAB{.column = 1, .row = CraftingTab::TAB_ROW};
constexpr PanelCell CRAFT_BUTTON{.column = 0, .row = CraftingTab::BUTTON_ROW};
constexpr PanelCell DISMANTLE_BUTTON{.column = 1, .row = CraftingTab::BUTTON_ROW};

}  // namespace

TEST_CASE("the crafting key and a click on a tab show the other tab, and the panel opens on the weapons",
          "[crafting]") {
    CraftingPanel match;
    CHECK(match.press({}) == std::nullopt);
    CHECK(match.press(OTHER_TAB) == PanelCue::TAKEN);
    REQUIRE(match.panel.tab() == PanelTab::CRAFTING);
    CHECK(match.panel.width() == match.panel.crafting_tab().width());
    CHECK(match.panel.height() == match.panel.crafting_tab().height());
    CHECK(match.panel.hovered_cell() == match.panel.crafting_tab().base_cell());
    CHECK(match.panel.hovered_weapon() == sim::Weapon::NONE);
    CHECK(match.press(OTHER_TAB) == PanelCue::TAKEN);
    CHECK(match.panel.tab() == PanelTab::WEAPONS);
    CHECK(match.panel.hovered_weapon() == BAZOOKA);

    // By the pointer, which stays on the tab it clicked.
    CHECK(match.click(THE_CRAFTING_TAB) == PanelCue::TAKEN);
    REQUIRE(match.panel.tab() == PanelTab::CRAFTING);
    CHECK(match.panel.hovered_cell() == THE_CRAFTING_TAB);
    CHECK(match.click(WEAPONS_TAB) == PanelCue::TAKEN);
    CHECK(match.panel.tab() == PanelTab::WEAPONS);
    CHECK(match.panel.hovered_cell() == WEAPONS_TAB);
    // A weapon there is the match's to choose, as ever.
    CHECK(match.click({.column = 0, .row = 0}) == std::nullopt);

    // Shut on the crafting tab, or as it was asked for, it opens on the other.
    for (const bool shown : {true, false}) {
        CAPTURE(shown);
        REQUIRE(match.panel.press(match.state, OTHER_TAB, false).has_value());
        if (shown) {
            match.update();
        }

        match.panel.close(match.stack);
        match.panel.open_panel(match.stack);
        match.update();
        CHECK(match.panel.tab() == PanelTab::WEAPONS);
        CHECK(match.panel.hovered_weapon() == BAZOOKA);
    }
}

TEST_CASE("with crafting off no press shows another tab", "[crafting]") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    match.state.setup.bt.on = true;
    WeaponPanel panel = built(match);
    CHECK(panel.press(match.state, OTHER_TAB, false) == std::nullopt);
    CHECK(panel.press(match.state, PICK, true) == std::nullopt);
    panel.update(match.state, 0, false, 1);
    CHECK(panel.tab() == PanelTab::WEAPONS);
}

TEST_CASE("a click on the crafting tab chooses a weapon, one of its family, and gives the order", "[crafting]") {
    CraftingPanel match;
    match.press(OTHER_TAB);
    const CraftingTab& tab = match.panel.crafting_tab();
    CHECK(match.click(match.cell_of(sim::Weapon::SHOTGUN)) == PanelCue::TAKEN);
    CHECK(tab.chosen() == sim::Weapon::SHOTGUN);
    CHECK(match.click({.column = 2, .row = CraftingTab::FAMILY_ROW}) == PanelCue::TAKEN);
    CHECK(tab.chosen() == sim::Weapon::LASER_SHOTGUN);
    CHECK(tab.base_cell() == match.cell_of(sim::Weapon::SHOTGUN));
    // The pointer stays where it clicked.
    CHECK(match.panel.hovered_cell() == PanelCell{.column = 2, .row = CraftingTab::FAMILY_ROW});

    // It has none to dismantle; it is made, and until that order is answered
    // no other is taken.
    CHECK(match.click(DISMANTLE_BUTTON) == PanelCue::REFUSED);
    CHECK_FALSE(match.panel.take_order().has_value());
    CHECK_FALSE(match.panel.order_waits());
    CHECK(match.click(CRAFT_BUTTON) == PanelCue::TAKEN);
    CHECK(match.panel.order_waits());
    CHECK(match.click(CRAFT_BUTTON) == PanelCue::REFUSED);
    CHECK(match.panel.take_order() ==
          sim::CraftOrder{.team = 1, .action = sim::CraftAction::MAKE, .weapon = sim::Weapon::LASER_SHOTGUN});
    CHECK_FALSE(match.panel.take_order().has_value());
    match.panel.set_order_waits(true);
    CHECK(match.click(CRAFT_BUTTON) == PanelCue::REFUSED);
    match.panel.set_order_waits(false);
    CHECK_FALSE(match.panel.order_waits());

    CHECK(match.click(match.cell_of(BAZOOKA)) == PanelCue::TAKEN);
    CHECK(match.click(DISMANTLE_BUTTON) == PanelCue::TAKEN);
    CHECK(match.panel.take_order() ==
          sim::CraftOrder{.team = 1, .action = sim::CraftAction::BREAK_DOWN, .weapon = BAZOOKA});
    // An order not taken is dropped as the panel opens again.
    CHECK(match.click(CRAFT_BUTTON) == PanelCue::TAKEN);
    match.panel.close(match.stack);
    match.panel.open_panel(match.stack);
    CHECK_FALSE(match.panel.take_order().has_value());
}

TEST_CASE("a click between the crafting tab's cells or on a part is refused", "[crafting]") {
    CraftingPanel match;
    match.press(OTHER_TAB);
    CHECK(match.click({.column = CraftingTab::TABS, .row = CraftingTab::TAB_ROW}) == PanelCue::REFUSED);
    match.panel.push_motion(0, 1000 * PIXEL);
    match.panel.apply_motion();
    match.panel.push_motion(1000 * PIXEL, 0);
    match.panel.apply_motion();
    REQUIRE(match.panel.hovered_cell() == CraftingTab::NO_CELL);
    CHECK(match.press({}, true) == PanelCue::REFUSED);
    // There the cursor stays as the tab is drawn anew, and a step finds the chosen.
    match.panel.rebuild(match.state, 0, false);
    CHECK(match.panel.hovered_cell() == CraftingTab::NO_CELL);
    match.panel.step(1, 0);
    CHECK(match.panel.hovered_cell() == match.panel.crafting_tab().base_cell());
}

TEST_CASE("a control's pick on the crafting tab goes on to what is chosen next", "[crafting]") {
    CraftingPanel match;
    match.press(OTHER_TAB);
    // A weapon with others crafted after it, to those.
    match.panel.point_at(match.cell_of(sim::Weapon::SHOTGUN));
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.hovered_cell() == PanelCell{.column = 0, .row = CraftingTab::FAMILY_ROW});
    CHECK(match.press({.columns = 1}) == std::nullopt);
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.crafting_tab().chosen() == sim::Weapon::TRIPLE_BARREL_SHOTGUN);
    CHECK(match.panel.hovered_cell() == CRAFT_BUTTON);
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.take_order().has_value());

    // Another to its buttons at once: the one the bench can do, or the first.
    match.panel.point_at(match.cell_of(BAZOOKA));
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.hovered_cell().row == CraftingTab::FAMILY_ROW);
    match.panel.point_at(match.cell_of(GRENADE));
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.hovered_cell() == CRAFT_BUTTON);
    match.state.bt.crafting.benches[0].parts = {};
    stock(match, GRENADE, 1);
    match.panel.point_at(match.cell_of(GRENADE));
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.hovered_cell() == DISMANTLE_BUTTON);
    match.state.data.teams.inventories[0].counts[static_cast<std::size_t>(GRENADE)] = 0;
    match.panel.point_at(match.cell_of(GRENADE));
    CHECK(match.press(PICK) == PanelCue::TAKEN);
    CHECK(match.panel.hovered_cell() == CRAFT_BUTTON);
}

TEST_CASE("a player with no team in a crafting match has a panel with no weapons", "[crafting]") {
    CraftingPanel match;
    constexpr std::int32_t NO_TEAMS_PLAYER = 5;
    match.panel.start(match.state, NO_TEAMS_PLAYER, false, LINE_HEIGHT);
    match.panel.set_team(match.state, 0);
    match.panel.open_panel(match.stack);
    match.panel.update(match.state, NO_TEAMS_PLAYER, false, 1);
    CHECK(match.panel.tab() == PanelTab::WEAPONS);
    CHECK(match.panel.hovered_weapon() == sim::Weapon::NONE);
}

TEST_CASE("the crafting tab shows the alliance picked in its row, and the cursor keeps its place there", "[crafting]") {
    CraftingPanel match(2);
    match.state.settings.roster[1].player = 0;
    match.panel.start(match.state, 0, false, LINE_HEIGHT);
    match.panel.set_team(match.state, 1);
    match.panel.open_panel(match.stack);
    match.update();
    REQUIRE(match.panel.multiple_alliances());
    match.press(OTHER_TAB);
    CHECK(match.panel.alliance_under_cursor() == -2);
    CHECK(match.panel.crafting_tab().team() == 1);
    match.panel.point_at({.column = 1, .row = CraftingTab::ALLIANCE_ROW});
    CHECK(match.panel.alliance_under_cursor() == 1);
    // The match's to answer, as on the weapons' tab.
    CHECK(match.press({}, true) == std::nullopt);
    match.panel.show_alliance(1);
    match.panel.mark_stale();
    match.update();
    CHECK(match.panel.tab() == PanelTab::CRAFTING);
    CHECK(match.panel.crafting_tab().team() == 2);
    CHECK(match.panel.alliance_under_cursor() == 1);

    // A line that moves up from under the cursor takes it along: here under a
    // roof, where the bench makes none of the match's weapons.
    stock(match, GRENADE, 1, 1);
    match.state.setup.has_border = true;
    match.panel.point_at(CRAFT_BUTTON);
    match.panel.rebuild(match.state, 0, false);
    CHECK(match.panel.hovered_cell() == CRAFT_BUTTON);
}

TEST_CASE("the panel has no cell for a vehicle's or a mounted gun's own weapon", "[bt weapons][vehicles]") {
    InputMatch match;
    stock(match, BAZOOKA, 1);
    match.state.setup.bt.on = true;
    match.state.bt.inventories[0].counts.fill(1);
    const WeaponPanel panel = built(match);
    std::int32_t own = 0;
    for (const auto& row : panel.grid().cells) {
        CHECK(std::ranges::none_of(row, wh::ids::mounted_weapon));
        own += static_cast<std::int32_t>(std::ranges::count_if(row, wh::ids::bt_weapon));
    }

    CHECK(own == static_cast<std::int32_t>(wh::ids::BT_WEAPON_COUNT + wh::ids::CRAFTED_WEAPON_COUNT));
}
