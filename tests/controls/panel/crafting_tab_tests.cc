// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel's crafting tab: the weapons it has, where each thing is, and
// the cursor's way between them.
#include <wh/controls/panel/crafting_tab.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/crafting/recipes.hh>

#include <support/input_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace wh::controls;
using wh::controls::testing::InputMatch;
using wh::sim::Weapon;
using Kinds = std::vector<Weapon>;

namespace {

constexpr CraftingTab::Room ROOM{.line_height = 18, .below = 27, .alliances = 10, .alliance_pitch = 40};

struct TabMatch : InputMatch {
    explicit TabMatch(std::int32_t teams = 2) : InputMatch(teams) {
        state.setup.bt.on = true;
        state.setup.bt.crafting.on = true;
        tab.lay_out(state, 0, 0, ROOM);
    }

    [[nodiscard]] std::size_t index_of(Weapon kind) const {
        return static_cast<std::size_t>(std::ranges::find(tab.bases(), kind) - tab.bases().begin());
    }

    CraftingTab tab;
};

}  // namespace

TEST_CASE("the orders go out for the player's first team of the alliance still in the match", "[crafting]") {
    InputMatch match(4);
    auto& roster = match.state.settings.roster;
    roster[1].player = 0;
    roster[1].alliance = 0;
    roster[3].alliance = 0;
    CHECK(crafting_team(match.state, 0, 0) == 1);
    match.state.data.teams.teams[0].eliminated = 1;
    CHECK(crafting_team(match.state, 0, 0) == 2);
    match.state.data.teams.teams[1].eliminated = 1;
    CHECK(crafting_team(match.state, 0, 0) == 1);
    CHECK(crafting_team(match.state, 0, 2) == 0);
    CHECK(crafting_team(match.state, 3, 0) == 4);
    // More teams than there is room for are not looked for.
    match.state.settings.team_count = 200;
    CHECK(crafting_team(match.state, 9, 9) == 0);
}

TEST_CASE("the tab has every weapon a bench makes once, those crafted after another in its family", "[crafting]") {
    TabMatch match;
    std::size_t made = 0;
    for (std::size_t base = 0; base < match.tab.bases().size(); ++base) {
        const Weapon kind = match.tab.bases().at(base);
        CHECK(wh::ids::crafted_from(kind) == kind);
        const Kinds family = match.tab.family_of(match.state, kind);
        CHECK(family.front() == kind);
        CHECK(family.size() <= 3);
        made += family.size();
    }

    std::size_t recipes = 0;
    for (std::size_t index = 1; index < wh::ids::ALL_WEAPON_COUNT; ++index) {
        recipes += wh::sim::recipe_of(static_cast<Weapon>(index)) ? 1U : 0U;
    }

    CHECK(made == recipes);
    CHECK(match.tab.chosen() == match.tab.bases().front());
    CHECK(match.tab.team() == 1);

    match.tab.choose_base(match.state, match.index_of(Weapon::SHOTGUN));
    CHECK(match.tab.family() == Kinds{Weapon::SHOTGUN, Weapon::TRIPLE_BARREL_SHOTGUN, Weapon::LASER_SHOTGUN});
    match.tab.choose_kind(2);
    CHECK(match.tab.chosen() == Weapon::LASER_SHOTGUN);
    // Laid out anew, what is chosen stays.
    match.tab.lay_out(match.state, 0, 0, ROOM);
    CHECK(match.tab.chosen() == Weapon::LASER_SHOTGUN);
}

TEST_CASE("under a roof the tab has what falls from the sky only while there is some to dismantle", "[crafting]") {
    TabMatch match;
    match.tab.choose_base(match.state, match.index_of(Weapon::AIR_STRIKE));
    match.state.setup.has_border = true;
    match.state.data.teams.inventories[0].counts[wh::ids::weapon_index(Weapon::AIR_STRIKE)] = 1;
    match.tab.lay_out(match.state, 0, 0, ROOM);
    CHECK(match.tab.chosen() == Weapon::AIR_STRIKE);
    CHECK(match.tab.family().size() == 1);
    match.state.data.teams.inventories[0].counts[wh::ids::weapon_index(Weapon::AIR_STRIKE)] = 0;
    match.tab.lay_out(match.state, 0, 0, ROOM);
    CHECK_FALSE(std::ranges::contains(match.tab.bases(), Weapon::AIR_STRIKE));
    // What was chosen is gone, so the first is.
    CHECK((match.tab.bases().empty() || match.tab.chosen() == match.tab.bases().front()));
}

TEST_CASE("a player without a team has nothing on the tab but the tabs and the parts", "[crafting]") {
    TabMatch match;
    match.tab.lay_out(match.state, 9, 0, ROOM);
    CHECK(match.tab.team() == 0);
    CHECK(match.tab.bases().empty());
    CHECK(match.tab.family().empty());
    CHECK(match.tab.chosen() == Weapon::NONE);
    CHECK(match.tab.base_cell() == PanelCell{.column = 0, .row = CraftingTab::TAB_ROW});
    CHECK(match.tab.box_of({.column = 0, .row = CraftingTab::BUTTON_ROW}) == PanelBox{});
    CHECK(match.tab.stepped(CraftingTab::NO_CELL, 0, 1) == match.tab.base_cell());
    CHECK(match.tab.stepped({.column = 1, .row = CraftingTab::TAB_ROW}, 0, 1).row == CraftingTab::ALLIANCE_ROW);
}

TEST_CASE("every cell of the tab lies on it, apart from the others, and is found at its middle", "[crafting]") {
    TabMatch match;
    match.tab.choose_base(match.state, match.index_of(Weapon::SHOTGUN));
    CHECK(match.tab.width() == 409);
    // It stands 24 above the bottom of the smallest screen, 480 lines high.
    CHECK(match.tab.height() <= 480 - 24);
    std::vector<PanelBox> boxes;
    for (std::int32_t row = 0; row <= CraftingTab::BUTTON_ROW; ++row) {
        for (std::int32_t column = 0; column < CraftingTab::COLUMNS; ++column) {
            const PanelCell cell{.column = column, .row = row};
            const PanelBox box = match.tab.box_of(cell);
            if (box == PanelBox{}) {
                continue;
            }

            CAPTURE(column, row);
            CHECK(box.left >= 0);
            CHECK(box.top >= 0);
            CHECK(box.left + box.width <= match.tab.width());
            CHECK(box.top + box.height <= match.tab.height());
            CHECK(match.tab.cell_at(box.middle_x(), box.middle_y()) == cell);
            CHECK(std::ranges::none_of(boxes, [&box](const PanelBox& other) {
                return box.left < other.left + other.width && other.left < box.left + box.width &&
                       box.top < other.top + other.height && other.top < box.top + box.height;
            }));
            boxes.push_back(box);
        }
    }

    // The weapons, the two tabs, the four parts, three of a family, two buttons
    // and the ten alliances.
    CHECK(boxes.size() == match.tab.bases().size() + 2 + 4 + 3 + 2 + 10);
    CHECK(match.tab.cell_at(match.tab.width() - 1, match.tab.name_box().middle_y()) == CraftingTab::NO_CELL);
    CHECK(match.tab.box_of(CraftingTab::NO_CELL) == PanelBox{});
    CHECK(match.tab.box_of({.column = 0, .row = -1}) == PanelBox{});
}

TEST_CASE("the lines of the tab stand below each other", "[crafting]") {
    TabMatch match;
    const CraftingTab& tab = match.tab;
    const auto below = [](const PanelBox& upper, const PanelBox& lower) {
        return upper.top + upper.height <= lower.top;
    };
    const auto last = static_cast<std::int32_t>(tab.bases().size()) - 1;
    CHECK(below(CraftingTab::part_box(3), CraftingTab::base_box(0)));
    CHECK(below(CraftingTab::base_box(last), tab.name_box()));
    CHECK(below(tab.name_box(), tab.about_box()));
    CHECK(below(tab.about_box(), tab.button_box(0)));
    CHECK(below(tab.button_box(1), tab.note_box(1)));
    CHECK(below(tab.note_box(0), tab.status_box()));
    CHECK(tab.family_box(2).left + tab.family_box(2).width < tab.about_box().left);
}

TEST_CASE("the cursor goes along a row to its ends, and to the nearest cell of the next", "[crafting]") {
    TabMatch match;
    match.tab.choose_base(match.state, match.index_of(Weapon::SHOTGUN));
    const CraftingTab& tab = match.tab;
    CHECK(tab.stepped({.column = 0, .row = 1}, -1, 0) == PanelCell{.column = 0, .row = 1});
    CHECK(tab.stepped({.column = 12, .row = 1}, 1, 0) == PanelCell{.column = 13, .row = 1});
    CHECK(tab.stepped({.column = 13, .row = 1}, 1, 0) == PanelCell{.column = 13, .row = 1});
    CHECK(tab.stepped({.column = 5, .row = 1}, 0, 1) == PanelCell{.column = 5, .row = 2});
    CHECK(tab.stepped({.column = 0, .row = 0}, 0, -1) == PanelCell{.column = 0, .row = CraftingTab::TAB_ROW});
    CHECK(tab.stepped({.column = 0, .row = CraftingTab::TAB_ROW}, 0, -1) ==
          PanelCell{.column = 0, .row = CraftingTab::TAB_ROW});
    const auto last_row = (static_cast<std::int32_t>(tab.bases().size()) - 1) / CraftingTab::COLUMNS;
    CHECK(tab.stepped({.column = 0, .row = last_row}, 0, 1) == PanelCell{.column = 0, .row = CraftingTab::FAMILY_ROW});
    CHECK(tab.stepped({.column = 1, .row = CraftingTab::FAMILY_ROW}, 0, 1) ==
          PanelCell{.column = 0, .row = CraftingTab::BUTTON_ROW});
    CHECK(tab.stepped({.column = 1, .row = CraftingTab::BUTTON_ROW}, 0, -1) ==
          PanelCell{.column = 2, .row = CraftingTab::FAMILY_ROW});
    CHECK(tab.stepped({.column = 1, .row = CraftingTab::BUTTON_ROW}, 0, 1) ==
          PanelCell{.column = 7, .row = CraftingTab::ALLIANCE_ROW});
    CHECK(tab.stepped(CraftingTab::NO_CELL, 1, 0) == tab.base_cell());
}
