// SPDX-License-Identifier: GPL-3.0-or-later
// apply_bt_choice and the starting stock (wh/sim/setup/bt_choice.hh).
#include <wh/ids/weapon.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/match_setup.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <memory>

using namespace wh::sim;
using wh::ids::Weapon;

TEST_CASE("a Bait & Tackle match starts with a little of each kind, the strongest held back", "[setup][bt weapons]") {
    const auto rows = setup::bt_starting_rows();
    CHECK(rows[wh::ids::bt_weapon_index(Weapon::STICKY_GRENADE)] == BtWeaponRow{.ammo = 3, .delay = 0, .crates = 2});
    CHECK(rows[wh::ids::bt_weapon_index(Weapon::BOOMERANG)] == BtWeaponRow{.ammo = 2, .delay = 0, .crates = 2});
    CHECK(rows[wh::ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE)] ==
          BtWeaponRow{.ammo = 1, .delay = 6, .crates = 1});
    for (const BtWeaponRow& row : rows) {
        CHECK(row.ammo > 0);
        CHECK(row.crates > 0);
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

    // And the versions of WA's weapons it names.
    BtVersions versions{};
    versions.back() = WeaponVersion::WORMS2;
    const auto versioned = std::make_unique<MatchSetup>();
    setup::apply_bt_choice(*versioned, {.on = true, .versions = versions});
    CHECK(versioned->bt.versions == versions);
    CHECK(named->bt.versions == BtVersions{});
}
