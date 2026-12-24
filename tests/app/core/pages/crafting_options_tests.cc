// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/crafting_options.hh>

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/crafting.hh>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using wh::app::change_crafting;
using wh::app::crafting_option_values;
using wh::rmlui::PageValue;
using wh::sim::CraftingPace;
using wh::sim::CraftingSetup;
using wh::sim::PartSupply;

namespace {

PageValue text(std::string_view value) { return std::string(value); }

}  // namespace

TEST_CASE("the crafting switches say whether a match has crafting, and how many parts it gives", "[app][crafting]") {
    const auto off = crafting_option_values({});
    CHECK(off.at("crafting") == text("Off"));
    CHECK(off.at("crafting_on") == PageValue(false));
    CHECK(off.at("crafting_pace") == text("Wait a turn"));
    CHECK(off.at("crafting_waits") == PageValue(true));
    CHECK(off.at("starting_parts") == text("Some"));
    CHECK(off.at("part_crates") == text("Some"));

    const auto on = crafting_option_values({.on = true,
                                            .starting_parts = PartSupply::NONE,
                                            .part_crates = PartSupply::LOTS,
                                            .pace = CraftingPace::SAME_TURN});
    CHECK(on.at("crafting") == text("On"));
    CHECK(on.at("crafting_on") == PageValue(true));
    CHECK(on.at("crafting_pace") == text("Same turn"));
    CHECK(on.at("crafting_waits") == PageValue(false));
    CHECK(on.at("starting_parts") == text("None"));
    CHECK(on.at("part_crates") == text("Lots"));
}

TEST_CASE("each crafting switch changes its own choice, the parts going round", "[app][crafting]") {
    CraftingSetup crafting;
    CHECK(change_crafting(crafting, wh::app::CRAFTING_ACTION));
    CHECK(crafting == CraftingSetup{.on = true});
    CHECK(change_crafting(crafting, wh::app::CRAFTING_PACE_ACTION));
    CHECK(crafting == CraftingSetup{.on = true, .pace = CraftingPace::SAME_TURN});
    CHECK(change_crafting(crafting, wh::app::CRAFTING_PACE_ACTION));
    CHECK(crafting == CraftingSetup{.on = true});
    CHECK(change_crafting(crafting, wh::app::STARTING_PARTS_ACTION));
    CHECK(crafting.starting_parts == PartSupply::LOTS);
    CHECK(change_crafting(crafting, wh::app::STARTING_PARTS_ACTION));
    CHECK(crafting.starting_parts == PartSupply::NONE);
    CHECK(change_crafting(crafting, wh::app::PART_CRATES_ACTION));
    CHECK(crafting == CraftingSetup{.on = true, .starting_parts = PartSupply::NONE, .part_crates = PartSupply::LOTS});
    CHECK(change_crafting(crafting, wh::app::CRAFTING_ACTION));
    CHECK_FALSE(crafting.on);

    const CraftingSetup before = crafting;
    CHECK_FALSE(change_crafting(crafting, "match:bt-weapons"));
    CHECK(crafting == before);
}

TEST_CASE("the crafting switches are known by their ids", "[app][crafting]") {
    CHECK(wh::app::is_crafting_option("crafting"));
    CHECK(wh::app::is_crafting_option("crafting-pace"));
    CHECK(wh::app::is_crafting_option("starting-parts"));
    CHECK(wh::app::is_crafting_option("part-crates"));
    CHECK_FALSE(wh::app::is_crafting_option("bt-weapons"));
}
