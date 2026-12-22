// SPDX-License-Identifier: GPL-3.0-or-later
// A Bait & Tackle match's own kinds (wh/sim/state/bt_match.hh): the kinds
// from 71 on, and their definitions, which only a B&T match reads from its
// own table.
#include <wh/ids/weapon.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/match_setup.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <memory>

using namespace wh::sim;

TEST_CASE("Bait & Tackle's kinds follow WA's: 71 on, each with its place in their own table", "[bt match]") {
    STATIC_CHECK_FALSE(wh::ids::bt_weapon(Weapon::CRATE_SHOWER));
    STATIC_CHECK(wh::ids::bt_weapon(Weapon::HOMING_CLUSTER_BOMB));
    STATIC_CHECK(wh::ids::bt_weapon(Weapon::BLACK_HOLE_GRENADE));
    STATIC_CHECK_FALSE(wh::ids::bt_weapon(static_cast<Weapon>(ALL_WEAPON_COUNT)));
    STATIC_CHECK(wh::ids::bt_weapon_index(Weapon::HOMING_CLUSTER_BOMB) == 0);
    STATIC_CHECK(wh::ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE) == 7);
    STATIC_CHECK(wh::ids::bt_weapon_index(Weapon::OMG_STRIKE) == 15);
    STATIC_CHECK(wh::ids::bt_weapon_index(Weapon::EMERGENCY_TELEPORT) == BT_WEAPON_COUNT - 1);
}

TEST_CASE("a Bait & Tackle match reads its own kinds' definitions from its own table, WA's from WA's", "[bt match]") {
    const auto setup = std::make_unique<MatchSetup>();
    const MatchSetup& seen = *setup;
    setup->bt.on = true;
    weapon_def(*setup, Weapon::BOOMERANG).shot_limit = 3;
    CHECK(setup->bt.weapons[wh::ids::bt_weapon_index(Weapon::BOOMERANG)].shot_limit == 3);
    CHECK(weapon_def(seen, Weapon::BOOMERANG).shot_limit == 3);

    weapon_def(*setup, Weapon::BAZOOKA).shot_limit = 2;
    CHECK(setup->weapons[1].shot_limit == 2);
    CHECK(weapon_def(seen, Weapon::BAZOOKA).shot_limit == 2);
    setup->bt.on = false;
    CHECK(weapon_def(seen, Weapon::BAZOOKA).shot_limit == 2);
    CHECK(weapon_def(*setup, Weapon::BAZOOKA).shot_limit == 2);
}
