// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::Weapon: the kinds WA.exe numbers 0 to 70.
#include <wh/ids/weapon.hh>

#include <catch2/catch_test_macros.hpp>

#include <utility>

using wh::ids::Weapon;

TEST_CASE("a weapon kind is its place in WA.exe's weapon table", "[weapon]") {
    CHECK(std::to_underlying(Weapon::NONE) == 0);
    CHECK(std::to_underlying(Weapon::BAZOOKA) == 1);
    CHECK(std::to_underlying(Weapon::NINJA_ROPE) == 37);
    CHECK(wh::ids::weapon_index(Weapon::BAZOOKA) == 1);
    CHECK(wh::ids::weapon_index(Weapon::CRATE_SHOWER) == wh::ids::WEAPON_COUNT - 1);
}

TEST_CASE("Bait & Tackle's kinds come after WA.exe's, each with its place in their own table", "[weapon]") {
    CHECK_FALSE(wh::ids::bt_weapon(wh::ids::Weapon::CRATE_SHOWER));
    CHECK(wh::ids::bt_weapon(wh::ids::Weapon::HOMING_CLUSTER_BOMB));
    CHECK(wh::ids::bt_weapon(wh::ids::Weapon::BLACK_HOLE_GRENADE));
    CHECK_FALSE(wh::ids::bt_weapon(static_cast<wh::ids::Weapon>(wh::ids::ALL_WEAPON_COUNT)));
    CHECK(wh::ids::bt_weapon_index(wh::ids::Weapon::HOMING_CLUSTER_BOMB) == 0);
    CHECK(wh::ids::bt_weapon_index(wh::ids::Weapon::EMERGENCY_TELEPORT) == wh::ids::BT_WEAPON_COUNT - 1);
}
