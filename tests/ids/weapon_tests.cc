// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::Weapon: the kinds WA.exe numbers 0 to 70.
#include <wh/ids/weapon.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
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
    CHECK(wh::ids::bt_weapon_index(wh::ids::Weapon::EMP_GRENADE) == wh::ids::BT_WEAPON_COUNT - 1);
}

TEST_CASE("the crafted kinds follow a scheme's, each made after a weapon WA.exe has", "[weapon]") {
    CHECK_FALSE(wh::ids::crafted_weapon(Weapon::BAZOOKA));
    CHECK_FALSE(wh::ids::crafted_weapon(Weapon::BLACK_HOLE_GRENADE));
    CHECK(wh::ids::crafted_weapon(Weapon::TRIPLE_BARREL_SHOTGUN));
    CHECK(wh::ids::bt_weapon_index(Weapon::WORMAGEDDON) ==
          wh::ids::BT_WEAPON_COUNT + wh::ids::CRAFTED_WEAPON_COUNT - 1);
    CHECK(wh::ids::crafted_from(Weapon::BOOMERANG) == Weapon::BOOMERANG);

    for (std::size_t kind = 0; kind < wh::ids::ALL_WEAPON_COUNT; ++kind) {
        const auto weapon = static_cast<Weapon>(kind);
        CHECK((wh::ids::crafted_from(weapon) != weapon) == wh::ids::crafted_weapon(weapon));
        CHECK_FALSE((wh::ids::crafted_weapon(weapon) && wh::ids::bt_weapon(wh::ids::crafted_from(weapon))));
    }
}

TEST_CASE("the kinds of the vehicles and the mounted guns are the last, and none is a crafted one", "[weapon]") {
    std::size_t mounted = 0;
    for (std::size_t kind = 0; kind <= wh::ids::ALL_WEAPON_COUNT; ++kind) {
        CAPTURE(kind);
        const auto weapon = static_cast<Weapon>(kind);
        const bool last = kind >= wh::ids::ALL_WEAPON_COUNT - wh::ids::MOUNTED_WEAPON_COUNT;
        CHECK(wh::ids::mounted_weapon(weapon) == (last && kind < wh::ids::ALL_WEAPON_COUNT));
        CHECK_FALSE((wh::ids::mounted_weapon(weapon) && wh::ids::crafted_weapon(weapon)));
        mounted += wh::ids::mounted_weapon(weapon) ? 1U : 0U;
    }

    CHECK(mounted == wh::ids::MOUNTED_WEAPON_COUNT);
    CHECK(wh::ids::mounted_weapon(Weapon::TANK_GUN));
    CHECK(wh::ids::bt_weapon_index(Weapon::DUBSTEP_GUN) == wh::ids::BT_KIND_COUNT - 1);
}
