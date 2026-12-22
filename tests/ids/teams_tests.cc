// SPDX-License-Identifier: GPL-3.0-or-later
// The match's limits on teams, and where an added colour stands in WA's tables
// (wh/ids/teams.hh).
#include <wh/ids/teams.hh>

#include <catch2/catch_test_macros.hpp>

using namespace wh::ids;

TEST_CASE("a match past WA's six teams is a wide one and goes through every slot", "[teams]") {
    CHECK_FALSE(wide_match(0));
    CHECK_FALSE(wide_match(6));
    CHECK(wide_match(7));
    CHECK(wide_match(10));
    CHECK(team_slots(1) == 6);
    CHECK(team_slots(6) == 6);
    CHECK(team_slots(7) == 10);
    CHECK(MOST_WORMS == 80);
}

TEST_CASE("a team's number is a slot of its match", "[teams]") {
    CHECK_FALSE(team_slot(0, 6));
    CHECK_FALSE(team_slot(-1, 10));
    CHECK(team_slot(1, 2));
    CHECK(team_slot(6, 2));
    CHECK_FALSE(team_slot(7, 6));
    CHECK(team_slot(7, 7));
    CHECK(team_slot(10, 7));
    CHECK_FALSE(team_slot(11, 10));
}

TEST_CASE("an added colour's entry comes after the ten of WA's tables", "[teams]") {
    for (std::int32_t colour = 0; colour < 6; ++colour) {
        CHECK_FALSE(added_colour(colour));
        CHECK(colour_entry(colour) == colour);
    }

    for (std::int32_t colour = 6; colour < 10; ++colour) {
        CHECK(added_colour(colour));
        CHECK(colour_entry(colour) == colour + 4);
    }

    CHECK_FALSE(added_colour(-1));
    CHECK_FALSE(added_colour(10));
    CHECK(colour_entry(-1) == -1);
    CHECK(colour_entry(10) == 10);
}
