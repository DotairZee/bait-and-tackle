// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/crafting_words.hh>

#include <wh/ids/weapon.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>

using wh::game::bench_status;
using wh::game::craft_note;
using wh::game::crafted_about;
using wh::game::dismantle_note;
using wh::ids::Weapon;
using wh::sim::CraftingBench;
using wh::sim::CraftingPace;
using wh::sim::CraftRefusal;

TEST_CASE("every crafted kind says what it does, and no other", "[game][crafting]") {
    for (std::size_t index = 0; index < wh::ids::ALL_WEAPON_COUNT; ++index) {
        CAPTURE(index);
        const auto kind = static_cast<Weapon>(index);
        CHECK(crafted_about(kind).empty() != wh::ids::crafted_weapon(kind));
    }
}

TEST_CASE("each button says what stands in its way, but for what the bench's line says", "[game][crafting]") {
    CHECK(craft_note(CraftRefusal::TOO_FEW_PARTS) == "Not enough parts");
    CHECK(craft_note(CraftRefusal::ENDLESS) == "It never runs out");
    CHECK(craft_note(CraftRefusal::NO_RECIPE) == "It can't be used on this map");
    CHECK(craft_note(CraftRefusal::OFF) == "The team is out of the match");
    CHECK(dismantle_note(CraftRefusal::ENDLESS) == "It never runs out, so it gives no parts");
    CHECK(dismantle_note(CraftRefusal::NONE_LEFT) == "You have none");
    for (const CraftRefusal refusal : {CraftRefusal::NONE, CraftRefusal::BENCH_USED, CraftRefusal::ORDER_WAITS}) {
        CHECK(craft_note(refusal).empty());
        CHECK(dismantle_note(refusal).empty());
    }
}

TEST_CASE("the bench's line follows it through a turn, at either speed", "[game][crafting]") {
    constexpr CraftingBench FREE{};
    constexpr CraftingBench MAKING{.making = Weapon::DYNAMITE, .used = 1};
    constexpr CraftingBench USED{.used = 1};
    const auto waits = [](const CraftingBench& bench, bool waiting) {
        return bench_status(CraftingPace::WAIT_A_TURN, bench, "Dynamite", waiting);
    };
    CHECK(waits(FREE, false) == "The bench makes or dismantles one thing a turn.");
    CHECK(waits(FREE, true) == "The bench is free again when your next turn starts.");
    CHECK(waits(USED, false) == "The bench is free again when your next turn starts.");
    CHECK(waits(MAKING, false) == "Making: Dynamite. You have it when your next turn starts.");
    CHECK(bench_status(CraftingPace::SAME_TURN, FREE, "", false) ==
          "Craft and dismantle as often as your parts allow.");
    CHECK(bench_status(CraftingPace::SAME_TURN, FREE, "", true) == "On its way to the bench.");
}
