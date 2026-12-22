// SPDX-License-Identifier: GPL-3.0-or-later
// apply_bt_choice and the starting stock (wh/sim/setup/bt_choice.hh).
#include <wh/ids/teams.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/match_setup.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

using namespace wh::sim;
using wh::ids::Weapon;

TEST_CASE("a Bait & Tackle match starts with a little of each kind, the strongest held back", "[setup][bt weapons]") {
    const auto rows = setup::bt_starting_rows();
    CHECK(rows[wh::ids::bt_weapon_index(Weapon::STICKY_GRENADE)] == BtWeaponRow{.ammo = 3, .delay = 0, .crates = 2});
    CHECK(rows[wh::ids::bt_weapon_index(Weapon::BOOMERANG)] == BtWeaponRow{.ammo = 2, .delay = 0, .crates = 2});
    CHECK(rows[wh::ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE)] ==
          BtWeaponRow{.ammo = 1, .delay = 6, .crates = 1});
    for (std::size_t kind = 0; kind < BT_WEAPON_COUNT; ++kind) {
        // The OMG Strike comes in crates alone.
        CHECK((rows.at(kind).ammo > 0) == (kind != wh::ids::bt_weapon_index(Weapon::OMG_STRIKE)));
        CHECK(rows.at(kind).crates > 0);
    }
}

TEST_CASE("the choice makes a match a Bait & Tackle match, or leaves a WA match as it is", "[setup][bt weapons]") {
    const auto wa = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*wa, {.on = false, .sentry_guns_on_land = 4});
    CHECK(*wa == *std::make_unique<MatchSetup>());

    const auto bt = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*bt, {.on = true, .sentry_guns_on_land = 4});
    CHECK(bt->bt.on);
    CHECK(bt->bt.rows == setup::bt_starting_rows());
    CHECK(bt->bt.sentry_guns_on_land == 4);

    // Rows the choice names are the match's.
    std::array<wh::sim::BtWeaponRow, wh::sim::BT_WEAPON_COUNT> rows{};
    rows.fill({.ammo = 9, .delay = 0, .crates = 4});
    const auto named = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*named, {.on = true, .rows = rows});
    CHECK(named->bt.rows == rows);

    // And the shots it counts.
    const auto counted = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*counted, {.on = true, .counts = {3, 2, 3, 6, 20}});
    CHECK(counted->bt.counts == BtCounts{3, 2, 3, 6, 20});

    // And the versions of WA's weapons it names.
    BtVersions versions{};
    versions.back() = WeaponVersion::WORMS2;
    const auto versioned = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*versioned, {.on = true, .versions = versions});
    CHECK(versioned->bt.versions == versions);
    CHECK(named->bt.versions == BtVersions{});
}

TEST_CASE("a match that is B&T's by its sudden death alone has none of its weapons", "[setup][bt weapons]") {
    std::array<wh::sim::BtWeaponRow, wh::sim::BT_WEAPON_COUNT> rows{};
    rows.fill({.ammo = 9, .delay = 0, .crates = 4});
    BtVersions versions{};
    versions.back() = WeaponVersion::WORMS2;
    const SuddenDeathRule rule{.start = SuddenDeathStart::WORM_TURNS, .turns = 3, .water_by_round = true};
    const auto match = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*match, {.on = true,
                                    .sentry_guns_on_land = 4,
                                    .rows = rows,
                                    .versions = versions,
                                    .weapons = false,
                                    .sudden_death = rule});
    CHECK(match->bt.on);
    CHECK(match->bt.sudden_death == rule);
    CHECK(match->bt.sentry_guns_on_land == 0);
    CHECK(match->bt.versions == BtVersions{});
    for (const BtWeaponRow& row : match->bt.rows) {
        CHECK(row == BtWeaponRow{});
    }
}

TEST_CASE("teams WA has no room for make a WA match a Bait & Tackle match without its weapons", "[setup][teams]") {
    std::array<std::optional<setup::TeamChoice>, wh::ids::MOST_TEAMS> teams{};
    for (std::size_t slot = 0; slot < wh::ids::WA_TEAMS; ++slot) {
        teams.at(slot).emplace().alliance = static_cast<std::int8_t>(slot);
    }

    CHECK_FALSE(setup::past_wa(teams));
    CHECK_FALSE(setup::bt_for_teams({}, teams).on);

    // A seventh team, or a colour that isn't WA's.
    teams.at(9).emplace().alliance = 0;
    CHECK(setup::past_wa(teams));
    const setup::BtChoice made = setup::bt_for_teams({}, teams);
    CHECK(made.on);
    CHECK_FALSE(made.weapons);
    teams.at(9).reset();
    teams.at(2).emplace().alliance = 6;
    CHECK(setup::past_wa(teams));

    // A slot past WA's six counts however few the teams are.
    teams = {};
    teams.at(0).emplace().alliance = 0;
    teams.at(6).emplace().alliance = 1;
    CHECK(setup::past_wa(teams));

    // A Bait & Tackle match keeps its own choice.
    const setup::BtChoice chosen{.on = true, .sentry_guns_on_land = 4};
    CHECK(setup::bt_for_teams(chosen, teams) == chosen);
}

TEST_CASE("a match can be Bait & Tackle's by its rules alone, with none of its weapons", "[setup][bt weapons]") {
    std::array<BtWeaponRow, BT_WEAPON_COUNT> rows{};
    rows.fill({.ammo = 9, .delay = 0, .crates = 4});
    const auto without = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*without, {.on = true, .rows = rows, .weapons = false, .crafting = {.on = true}});
    CHECK(without->bt.on);
    CHECK(without->bt.crafting.on);
    for (const BtWeaponRow& row : without->bt.rows) {
        CHECK(row.ammo == 0);
        CHECK(row.crates == 0);
    }
}
