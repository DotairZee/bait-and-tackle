// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/crafting_page.hh>

#include <wh/ids/weapon.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using wh::app::bench_kinds;
using wh::app::bench_tile_id;
using wh::app::bench_tile_kind;
using wh::app::crafting_page_values;
using wh::ids::Weapon;
using wh::rmlui::PageField;
using wh::rmlui::PageFields;
using wh::rmlui::PageRows;
using wh::rmlui::PageValue;
using wh::rmlui::PageValues;
using wh::sim::PartSupply;

namespace {

PageValue text(std::string_view value) { return std::string(value); }

PageField field(std::string_view value) { return std::string(value); }

// A match with crafting on, and a name of its own for each kind.
struct Benched {
    explicit Benched(PartSupply parts)
        : match({.bt = {.on = true, .crafting = {.on = true, .starting_parts = parts}}}) {
        for (std::size_t kind = 0; kind < wh::ids::ALL_WEAPON_COUNT; ++kind) {
            names.push_back(std::format("Kind {}", kind));
        }
    }

    [[nodiscard]] wh::sim::MatchState& state() { return match.built->state; }

    [[nodiscard]] PageValues values(Weapon lit, bool waiting = false) {
        return crafting_page_values({.match = state(), .team = 1, .lit = lit, .waiting = waiting, .names = names});
    }

    wh::testing::SyntheticMatch match;
    std::vector<std::string> names;
};

const PageRows& rows(const PageValues& values, std::string_view list) {
    return std::get<PageRows>(values.at(std::string(list)));
}

const PageFields* tile_of(const PageValues& values, std::string_view list, Weapon kind) {
    const PageRows& tiles = rows(values, list);
    const auto found = std::ranges::find_if(
        tiles, [&](const PageFields& tile) { return tile.at("id") == field(bench_tile_id(kind)); });
    return found == tiles.end() ? nullptr : &*found;
}

}  // namespace

TEST_CASE("a tile's id names its kind, and nothing else is a tile's id", "[app][crafting]") {
    CHECK(bench_tile_id(Weapon::BAZOOKA) == "craft-1");
    CHECK(bench_tile_kind(bench_tile_id(Weapon::WORMAGEDDON)) == Weapon::WORMAGEDDON);
    for (const std::string_view other :
         {"", "bazooka", "craft-", "craft-0", "craft-1x", "craft-make", "craft-dismantle", "craft-9999"}) {
        CAPTURE(other);
        CHECK_FALSE(bench_tile_kind(other).has_value());
    }
}

TEST_CASE("the page has the crafted kinds, the weapons and the utilities apart, and the parts the team has",
          "[app][crafting]") {
    Benched bench(PartSupply::LOTS);
    const PageValues values = bench.values(Weapon::TRIPLE_BARREL_SHOTGUN);
    CHECK(rows(values, "parts").size() == wh::sim::CRAFTING_PARTS);
    CHECK(rows(values, "parts").front().at("name") == field("Scrap"));
    CHECK(rows(values, "parts").front().at("icon") == field("picture:part-scrap"));
    CHECK(rows(values, "parts").front().at("have") ==
          field(std::to_string(wh::sim::starting_parts(PartSupply::LOTS).front())));

    const PageFields* crafted = tile_of(values, "crafted", Weapon::TRIPLE_BARREL_SHOTGUN);
    REQUIRE(crafted != nullptr);
    CHECK(crafted->at("ready") == PageField(true));
    CHECK(crafted->at("off") == PageField(false));
    CHECK(crafted->at("have") == field(""));
    CHECK(crafted->at("name") == field(std::format("Kind {}", wh::ids::weapon_index(Weapon::TRIPLE_BARREL_SHOTGUN))));
    CHECK(tile_of(values, "weapons", Weapon::DYNAMITE) != nullptr);
    CHECK(tile_of(values, "utilities", Weapon::JET_PACK) != nullptr);
    CHECK(tile_of(values, "weapons", Weapon::JET_PACK) == nullptr);
    // Skip Go is no thing to make.
    CHECK(tile_of(values, "weapons", Weapon::SKIP_GO) == nullptr);
}

TEST_CASE("the card says what the lit kind takes, what it gives and what stands in the way", "[app][crafting]") {
    Benched rich(PartSupply::LOTS);
    const PageValues shotgun = rich.values(Weapon::TRIPLE_BARREL_SHOTGUN);
    CHECK(shotgun.at("lit_have") == text("You have none"));
    CHECK(shotgun.at("lit_about") != text(""));
    CHECK(shotgun.at("can_craft") == PageValue(true));
    CHECK(shotgun.at("can_dismantle") == PageValue(false));
    CHECK(shotgun.at("craft_note") == text(""));
    CHECK(shotgun.at("dismantle_note") == text("You have none"));
    CHECK(shotgun.at("back_to") == text(std::format("#{}", bench_tile_id(Weapon::TRIPLE_BARREL_SHOTGUN))));
    REQUIRE(rows(shotgun, "needs").size() == 2);
    CHECK(rows(shotgun, "needs").front().at("count") == field("4"));
    CHECK(rows(shotgun, "needs").front().at("short") == PageField(false));
    // Its rarest part is lost.
    CHECK(rows(shotgun, "gives").size() == 1);

    Benched poor(PartSupply::NONE);
    const PageValues short_of = poor.values(Weapon::TRIPLE_BARREL_SHOTGUN);
    CHECK(short_of.at("can_craft") == PageValue(false));
    CHECK(short_of.at("craft_note") == text("Not enough parts"));
    CHECK(rows(short_of, "needs").front().at("short") == PageField(true));

    // What never runs out is neither made nor dismantled.
    rich.state().data.teams.inventories.at(0).counts.at(wh::ids::weapon_index(Weapon::BAZOOKA)) = -1;
    const PageValues infinite = rich.values(Weapon::BAZOOKA);
    CHECK(infinite.at("lit_have") == text("You have \u221E"));
    CHECK(infinite.at("craft_note") == text("It never runs out"));
    CHECK(infinite.at("dismantle_note") == text("It never runs out, so it gives no parts"));
    CHECK(infinite.at("lit_about") == text(""));
}

TEST_CASE("every crafted kind says what it does", "[app][crafting]") {
    Benched bench(PartSupply::SOME);
    for (std::size_t kind = wh::ids::WEAPON_COUNT + wh::ids::BT_WEAPON_COUNT;
         kind < wh::ids::WEAPON_COUNT + wh::ids::BT_WEAPON_COUNT + wh::ids::CRAFTED_WEAPON_COUNT; ++kind) {
        CAPTURE(kind);
        CHECK(bench.values(static_cast<Weapon>(kind)).at("lit_about") != text(""));
    }
}

TEST_CASE("the status line follows the bench through a turn", "[app][crafting]") {
    Benched bench(PartSupply::LOTS);
    CHECK(bench.values(Weapon::DYNAMITE).at("status") == text("The bench makes or dismantles one thing a turn."));

    // An order on its way: nothing more is taken.
    const PageValues waiting = bench.values(Weapon::DYNAMITE, true);
    CHECK(waiting.at("status") == text("The bench is free again when your next turn starts."));
    CHECK(waiting.at("can_craft") == PageValue(false));

    wh::sim::CraftingBench& own = bench.state().bt.crafting.benches.at(0);
    own.used = 1;
    own.making = Weapon::DYNAMITE;
    const PageValues making = bench.values(Weapon::DYNAMITE);
    CHECK(std::get<std::string>(making.at("status")).starts_with("Making: Kind "));
    CHECK(making.at("can_craft") == PageValue(false));
    CHECK(making.at("craft_note") == text(""));
}

TEST_CASE("with no bench the page has every value, and nothing in any", "[app][crafting]") {
    const wh::testing::SyntheticMatch wa;
    const PageValues none =
        crafting_page_values({.match = wa.built->state, .team = 1, .lit = Weapon::NONE, .waiting = false, .names = {}});
    CHECK((none == wh::app::empty_crafting_values()));
    CHECK(bench_kinds(wa.built->state, 1).empty());

    Benched bench(PartSupply::SOME);
    const PageValues some = bench.values(Weapon::BAZOOKA);
    // A name one has and the other lacks would leave the page's binding dead.
    CHECK(some.size() == none.size());
    for (const auto& [name, value] : some) {
        CAPTURE(name);
        CHECK(none.contains(name));
        CHECK((none.contains(name) && none.at(name).index() == value.index()));
    }
}
