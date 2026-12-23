// SPDX-License-Identifier: GPL-3.0-or-later
// What each weapon is made from and breaks down to
// (wh/sim/crafting/recipes.hh).
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/bt_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <numeric>

using namespace wh::sim;

TEST_CASE("every weapon and utility is made from parts, but Skip Go, Surrender, and the mounted ones", "[crafting]") {
    for (std::int32_t number = 1; number < static_cast<std::int32_t>(ALL_WEAPON_COUNT); ++number) {
        CAPTURE(number);
        const Weapon weapon = weapon_kind(number);
        const bool always_had =
            weapon == Weapon::SKIP_GO || weapon == Weapon::SURRENDER || wh::ids::mounted_weapon(weapon);
        CHECK(recipe_of(weapon).has_value() != always_had);
        CHECK(parts_from(weapon).has_value() != always_had);
    }

    CHECK_FALSE(recipe_of(Weapon::NONE).has_value());
    // Worms W.M.D's own figures for one of its.
    CHECK(recipe_of(Weapon::WORM_STINGER) == PartCounts{2, 2, 0, 0});
}

TEST_CASE("a weapon broken down gives its recipe back without its rarest part", "[crafting]") {
    CHECK(recipe_of(Weapon::BAZOOKA) == PartCounts{2, 2, 0, 0});
    CHECK(parts_from(Weapon::BAZOOKA) == PartCounts{2, 0, 0, 0});
    CHECK(parts_from(Weapon::HOLY_GRENADE) == PartCounts{8, 4, 0, 0});
    CHECK(parts_from(Weapon::BANANA_BOMB) == PartCounts{8, 4, 2, 0});

    // So nothing pays for itself.
    for (std::int32_t number = 1; number < static_cast<std::int32_t>(ALL_WEAPON_COUNT); ++number) {
        if (const auto cost = recipe_of(weapon_kind(number))) {
            const PartCounts back = parts_from(weapon_kind(number)).value_or(PartCounts{});
            CHECK(std::ranges::equal(back, *cost, std::less_equal{}));
            CHECK(std::accumulate(back.begin(), back.end(), 0) < std::accumulate(cost->begin(), cost->end(), 0));
            CHECK(std::accumulate(back.begin(), back.end(), 0) > 0);
        }
    }
}

TEST_CASE("a crafted kind costs more than the weapon it is made after", "[crafting]") {
    for (std::int32_t number = 1; number < static_cast<std::int32_t>(ALL_WEAPON_COUNT); ++number) {
        const Weapon kind = weapon_kind(number);
        if (wh::ids::crafted_weapon(kind)) {
            CAPTURE(number);
            const PartCounts cost = recipe_of(kind).value_or(PartCounts{});
            const PartCounts base = recipe_of(wh::ids::crafted_from(kind)).value_or(PartCounts{});
            CHECK(base != PartCounts{});
            CHECK(std::ranges::equal(cost, base, std::greater_equal{}));
            CHECK(cost != base);
        }
    }
}

TEST_CASE("an alliance starts with as many parts as the match gives", "[crafting]") {
    CHECK(starting_parts(PartSupply::NONE) == PartCounts{});
    CHECK(starting_parts(PartSupply::FEW) == PartCounts{4, 2, 1, 1});
    CHECK(starting_parts(PartSupply::SOME) == PartCounts{8, 6, 2, 2});
    CHECK(starting_parts(PartSupply::LOTS) == PartCounts{12, 10, 6, 3});
}
