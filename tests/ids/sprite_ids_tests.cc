// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::sprite_ids: the numbers WA.exe 3.8.1 registers its sprites under.
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>

#include <catch2/catch_test_macros.hpp>

#include <utility>

using wh::ids::Sprite;

TEST_CASE("a sprite's number is the one its table entry registers it under", "[sprite_ids]") {
    CHECK(std::to_underlying(Sprite::CRSHAIRR) == 2);
    CHECK(std::to_underlying(Sprite::GRAVE1) == 14);
    CHECK(std::to_underlying(Sprite::WROLL) == 148);
    CHECK(std::to_underlying(Sprite::WDROWN) == 640);
}

TEST_CASE("the sprites registered one by one keep their numbers", "[sprite_ids]") {
    CHECK(std::to_underlying(Sprite::CDROM) == 1);
    CHECK(std::to_underlying(Sprite::LAYER) == 620);
    CHECK(std::to_underlying(Sprite::BACK) == 621);
    CHECK(std::to_underlying(Sprite::DEBRIS) == 622);
}

TEST_CASE("a file registered under a second number names it with the number", "[sprite_ids]") {
    CHECK(std::to_underlying(Sprite::GRAVE1_628) == 628);
    CHECK(std::to_underlying(Sprite::MINEON_643) == 643);
}

TEST_CASE("Bait & Tackle's sprites follow the game's, each held as its weapon's forerunner", "[sprite_ids]") {
    using wh::ids::BtSprite;
    CHECK(wh::ids::FIRST_BT_SPRITE == std::to_underlying(wh::ids::Sprite::WBZ5LNKD) + 1);
    CHECK(wh::ids::LAST_BT_SPRITE == std::to_underlying(BtSprite::PARTS_CRATE_PARACHUTE));
    constexpr auto GRENADE = std::to_underlying(wh::ids::Sprite::GRENADE);
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::BOOMERANG)) == GRENADE);
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::STICKY)) == GRENADE);
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::BLACK_HOLE)) == GRENADE);
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::GAS_GRENADE)) == GRENADE);
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::FERRET)) == std::to_underlying(wh::ids::Sprite::COWWALK));
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::TERMITE)) == std::to_underlying(wh::ids::Sprite::COWWALK));
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::SENTRY)) == std::to_underlying(wh::ids::Sprite::DYNAMITE));
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::TOTEM)) == std::to_underlying(wh::ids::Sprite::DYNAMITE));
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::PHONE_BATTERY)) == GRENADE);
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::BUFFALO)) == std::to_underlying(wh::ids::Sprite::COWWALK));
    CHECK(wh::ids::held_sprite(std::to_underlying(BtSprite::VORTEX)) == std::to_underlying(BtSprite::VORTEX));
    CHECK(wh::ids::held_sprite(GRENADE) == GRENADE);
}

TEST_CASE("a worm's pose has the weapon of Bait & Tackle's own art in its hand", "[sprite_ids]") {
    using wh::ids::held_pose;
    using wh::ids::Weapon;
    constexpr std::uint32_t DRAW = std::to_underlying(Sprite::WGRNLNK);
    constexpr std::uint32_t AIM = std::to_underlying(Sprite::WTHRGRN);
    constexpr std::uint32_t FIRST = wh::ids::FIRST_HELD_SPRITE;
    CHECK(held_pose(DRAW, Weapon::BOOMERANG) == FIRST);
    CHECK(held_pose(DRAW + 2, Weapon::BOOMERANG) == FIRST + 2);
    CHECK(held_pose(AIM, Weapon::BOOMERANG) == FIRST + 3);
    CHECK(held_pose(AIM + 2, Weapon::BOOMERANG) == FIRST + 5);
    CHECK(held_pose(DRAW, Weapon::STICKY_GRENADE) == FIRST + 6);
    CHECK(held_pose(AIM + 1, Weapon::BLACK_HOLE_GRENADE) == FIRST + 16);
    CHECK(held_pose(std::to_underlying(Sprite::WDYNLNK), Weapon::SENTRY_GUN) == FIRST + 18);
    CHECK(held_pose(std::to_underlying(Sprite::WCOWLNKD), Weapon::BUFFALO_OF_LIES) == FIRST + 23);
    CHECK(held_pose(DRAW, Weapon::GAS_GRENADE) == FIRST + 24);
    CHECK(held_pose(AIM, Weapon::GAS_GRENADE) == FIRST + 27);
    CHECK(held_pose(std::to_underlying(Sprite::WCOWLNK), Weapon::FERRETS) == FIRST + 30);
    CHECK(held_pose(std::to_underlying(Sprite::WCOWLNKD), Weapon::TERMITES) == FIRST + 35);
    CHECK(held_pose(std::to_underlying(Sprite::WFLMD), Weapon::GAS_PUMP) == FIRST + 41);
    CHECK(held_pose(std::to_underlying(Sprite::WDYNLNK), Weapon::WORSHIP) == FIRST + 42);
    CHECK(held_pose(std::to_underlying(Sprite::WDYNLNK), Weapon::ELECTROMAGNET) == FIRST + 45);
    CHECK(held_pose(std::to_underlying(Sprite::WDYNLNK), Weapon::UNWANTED_PRESENT) == FIRST + 48);
    CHECK(held_pose(DRAW, Weapon::PHONE_BATTERY) == FIRST + 51);
    CHECK(held_pose(AIM + 2, Weapon::PHONE_BATTERY) == wh::ids::LAST_HELD_SPRITE);

    // The game's own weapons, the kinds that look like them, and every other
    // pose keep theirs.
    CHECK(held_pose(DRAW, Weapon::GRENADE) == DRAW);
    CHECK(held_pose(DRAW, Weapon::NONE) == DRAW);
    CHECK(held_pose(AIM, Weapon::HOMING_CLUSTER_BOMB) == AIM);
    CHECK(held_pose(DRAW - 1, Weapon::BOOMERANG) == DRAW - 1);
    CHECK(held_pose(DRAW + 3, Weapon::BOOMERANG) == DRAW + 3);
    CHECK(held_pose(AIM + 3, Weapon::BOOMERANG) == AIM + 3);
    CHECK(held_pose(DRAW, Weapon::SENTRY_GUN) == DRAW);
}

TEST_CASE("a team's picture is the game's for its colour, or an added colour's own after the held poses",
          "[sprite_ids]") {
    using wh::ids::team_sprite;
    CHECK(team_sprite(Sprite::CRSHAIRR, 5) == std::to_underlying(Sprite::CRSHAIRR) + 5U);
    CHECK(team_sprite(Sprite::CRSHAIRR, 6) == wh::ids::LAST_HELD_SPRITE + 1U);
    CHECK(team_sprite(Sprite::CRSHAIRR, 9) == wh::ids::LAST_HELD_SPRITE + 4U);
    CHECK(team_sprite(Sprite::MARKERR, 9) == wh::ids::LAST_HELD_SPRITE + 20U);
    // A sprite that is no family's, and a colour that is no team's.
    CHECK(team_sprite(Sprite::GRENADE, 6) == std::to_underlying(Sprite::GRENADE) + 6U);
    CHECK(team_sprite(Sprite::MARKERR, 10) == std::to_underlying(Sprite::MARKERR) + 10U);
}
