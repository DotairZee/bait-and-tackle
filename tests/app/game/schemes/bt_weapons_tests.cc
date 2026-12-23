// SPDX-License-Identifier: GPL-3.0-or-later
// wh::game's names and Match setup icons of Bait & Tackle's own weapons.
#include <wh/assets/dir_archive.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/crafting.hh>

#include <support/image_record.hh>
#include <support/test_archive.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using wh::assets::DirArchive;
using wh::assets::Rgb;
using wh::game::bt_weapon_icons;
using wh::game::bt_weapon_name;
using wh::ids::Weapon;
using wh::renderer::testing::image_record;
using wh::renderer::testing::StoredRecord;
using wh::renderer::testing::test_archive_bytes;

TEST_CASE("Bait & Tackle's weapons have their own names, and the game's none here", "[game][bt weapons]") {
    CHECK(bt_weapon_name(Weapon::HOMING_CLUSTER_BOMB) == "Homing Cluster");
    CHECK(bt_weapon_name(Weapon::BOOMERANG) == "Boomerang");
    CHECK(bt_weapon_name(Weapon::BLACK_HOLE_GRENADE) == "Black Hole Grenade");
    CHECK(bt_weapon_name(Weapon::TRIPLE_BARREL_SHOTGUN) == "Triple Barrel Shotgun");
    CHECK(bt_weapon_name(Weapon::WORMAGEDDON) == "Wormageddon");
    CHECK(bt_weapon_name(Weapon::TANK_GUN) == "Tank Gun");
    CHECK(bt_weapon_name(Weapon::ROCKET_FLIP) == "Rocket Flip");
    CHECK(bt_weapon_name(Weapon::MOUNTED_MORTAR) == "Mounted Mortar");
    CHECK(bt_weapon_name(Weapon::DUBSTEP_GUN) == "Dubstep Gun");
    CHECK(bt_weapon_name(Weapon::BAZOOKA).empty());
}

TEST_CASE("a Bait & Tackle weapon's tile icon is its hi picture from bt.dir, see-through at pixel 0 and black",
          "[game][bt weapons]") {
    constexpr Rgb RED{.red = 0xFF, .green = 0, .blue = 0};
    constexpr Rgb BLACK{.red = 0, .green = 0, .blue = 0};
    constexpr Rgb TEAL{.red = 0x1F, .green = 0xB5, .blue = 0xA8};
    const std::vector<StoredRecord> stored{
        {.name = "hi\\boomerang.img", .record = image_record(3, 1, {BLACK, TEAL}, {2, 0, 1})},
        {.name = "lo\\sentrygun.img", .record = image_record(1, 1, {RED}, {1})},
        {.name = "hi\\blackhole.img", .record = image_record(1, 1, {}, {0x80}, true)},
    };
    const auto bt = DirArchive::open(test_archive_bytes(stored));
    REQUIRE(bt.has_value());

    const wh::game::BtWeaponIcons icons = bt_weapon_icons(*bt);
    const auto& boomerang = icons.at(wh::ids::bt_weapon_index(Weapon::BOOMERANG));
    CHECK(boomerang == std::optional(wh::game::MenuIcon{
                           .width = 3, .height = 1, .rgba = {0x1F, 0xB5, 0xA8, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0}}));
    // Only the hi picture counts; a 1-bit one is no icon; one bt.dir lacks
    // is none.
    CHECK_FALSE(icons.at(wh::ids::bt_weapon_index(Weapon::SENTRY_GUN)).has_value());
    CHECK_FALSE(icons.at(wh::ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE)).has_value());
    CHECK_FALSE(icons.at(wh::ids::bt_weapon_index(Weapon::CLONED_SHEEP)).has_value());
}

TEST_CASE("each crafting part's picture is its own from bt.dir, and none where bt.dir lacks it", "[game][crafting]") {
    constexpr Rgb BLACK{.red = 0, .green = 0, .blue = 0};
    constexpr Rgb GOLD{.red = 0xE0, .green = 0xB0, .blue = 0x20};
    const std::vector<StoredRecord> stored{
        {.name = "hi\\part-cog.img", .record = image_record(2, 1, {BLACK, GOLD}, {2, 0})},
    };
    const auto bt = DirArchive::open(test_archive_bytes(stored));
    REQUIRE(bt.has_value());

    const wh::game::PartIcons parts = wh::game::part_icons(*bt);
    CHECK(parts.at(static_cast<std::size_t>(wh::sim::CraftingPart::COG)) ==
          std::optional(wh::game::MenuIcon{.width = 2, .height = 1, .rgba = {0xE0, 0xB0, 0x20, 0xFF, 0, 0, 0, 0}}));
    CHECK_FALSE(parts.at(static_cast<std::size_t>(wh::sim::CraftingPart::SCRAP)).has_value());
}
