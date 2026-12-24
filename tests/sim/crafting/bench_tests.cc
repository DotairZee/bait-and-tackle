// SPDX-License-Identifier: GPL-3.0-or-later
// The benches as a match plays (crafting/bench.hh): what an order does and
// what stands in its way, what a turn's start brings, and crates of parts.
#include <crafting/bench.hh>
#include <teams/team_records.hh>

#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/bt_match.hh>

#include <support/test_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <set>

using namespace wh::sim;
using testing::TestMatch;

namespace {

// Teams 1 and 2, each its own alliance, in a match with crafting on.
struct Workshop : TestMatch {
    Workshop() : TestMatch({1, 1}) {
        state.setup.bt.on = true;
        state.setup.bt.crafting = {.on = true};
        // Every weapon is defined but where a test says otherwise.
        for (WeaponDef& weapon : state.setup.weapons) {
            weapon.defined = 1;
        }

        lay_out_benches(state);
    }

    CraftingBench& bench(std::size_t alliance) { return state.bt.crafting.benches.at(alliance); }

    [[nodiscard]] CraftRefusal refusal(CraftAction action, Weapon weapon, std::int32_t team = 1) const {
        return craft_refusal(state, {.team = team, .action = action, .weapon = weapon});
    }

    void order(CraftAction action, Weapon weapon, std::int32_t team = 1) {
        const CraftingBench* const taking = bench_of(state, team);
        REQUIRE(taking != nullptr);
        take_craft_order(state, {.team = team, .action = action, .weapon = weapon, .number = taking->next_order});
    }
};

}  // namespace

TEST_CASE("a round starts with every alliance's parts on its bench, and none with crafting off", "[crafting]") {
    Workshop shop;
    CHECK(shop.bench(0).parts == PartCounts{8, 6, 2, 2});
    CHECK(shop.bench(1).parts == PartCounts{8, 6, 2, 2});
    shop.state.setup.bt.crafting.on = false;
    lay_out_benches(shop.state);
    CHECK(shop.state.bt.crafting == CraftingState<BT_ALLIANCES>{});
}

TEST_CASE("a weapon's parts leave the bench at once and it comes at its alliance's next turn", "[crafting]") {
    Workshop shop;
    shop.order(CraftAction::MAKE, Weapon::BAZOOKA_PIE);
    CHECK(shop.bench(0).parts == PartCounts{4, 2, 2, 2});
    CHECK(shop.bench(0).making == Weapon::BAZOOKA_PIE);
    CHECK(shop.bench(0).used == 1);
    CHECK(ammo_count(shop.state, 0, Weapon::BAZOOKA_PIE) == 0);

    // The other alliance's turn brings it nothing.
    CHECK(open_bench(shop.state, 2) == Weapon::NONE);
    CHECK(shop.bench(0).making == Weapon::BAZOOKA_PIE);

    CHECK(open_bench(shop.state, 1) == Weapon::BAZOOKA_PIE);
    CHECK(ammo_count(shop.state, 0, Weapon::BAZOOKA_PIE) == 1);
    CHECK(shop.bench(0).making == Weapon::NONE);
    CHECK(shop.bench(0).used == 0);
}

TEST_CASE("a weapon broken down goes and its parts come at once", "[crafting]") {
    Workshop shop;
    ammo_count(shop.state, 0, Weapon::HOLY_GRENADE) = 2;
    shop.order(CraftAction::BREAK_DOWN, Weapon::HOLY_GRENADE);
    CHECK(ammo_count(shop.state, 0, Weapon::HOLY_GRENADE) == 1);
    CHECK(shop.bench(0).parts == PartCounts{16, 10, 2, 2});
    CHECK(shop.bench(0).making == Weapon::NONE);
    CHECK(shop.bench(0).used == 1);

    // One thing a turn.
    CHECK(shop.refusal(CraftAction::BREAK_DOWN, Weapon::HOLY_GRENADE) == CraftRefusal::BENCH_USED);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::BAZOOKA) == CraftRefusal::BENCH_USED);
    open_bench(shop.state, 1);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::BAZOOKA) == CraftRefusal::NONE);
}

TEST_CASE("where nothing waits, a weapon comes at once and the bench takes as many orders as the parts allow",
          "[crafting]") {
    Workshop shop;
    shop.state.setup.bt.crafting.pace = CraftingPace::SAME_TURN;
    shop.order(CraftAction::MAKE, Weapon::BAZOOKA_PIE);
    CHECK(shop.bench(0).parts == PartCounts{4, 2, 2, 2});
    CHECK(shop.bench(0).making == Weapon::NONE);
    CHECK(shop.bench(0).used == 0);
    CHECK(ammo_count(shop.state, 0, Weapon::BAZOOKA_PIE) == 1);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::BAZOOKA_PIE) == CraftRefusal::TOO_FEW_PARTS);

    // What it breaks down goes into the next at once.
    ammo_count(shop.state, 0, Weapon::HOLY_GRENADE) = 1;
    shop.order(CraftAction::BREAK_DOWN, Weapon::HOLY_GRENADE);
    CHECK(shop.bench(0).parts == PartCounts{12, 6, 2, 2});
    shop.order(CraftAction::MAKE, Weapon::BAZOOKA_PIE);
    CHECK(ammo_count(shop.state, 0, Weapon::BAZOOKA_PIE) == 2);
    CHECK(shop.bench(0).parts == PartCounts{8, 2, 2, 2});
    CHECK(shop.bench(0).next_order == 3);

    // The turn's start brings nothing more.
    CHECK(open_bench(shop.state, 1) == Weapon::NONE);
    CHECK(ammo_count(shop.state, 0, Weapon::BAZOOKA_PIE) == 2);
}

TEST_CASE("an order is taken once, however often it comes and whenever its copy does", "[crafting]") {
    Workshop shop;
    const CraftOrder order{.team = 1, .action = CraftAction::MAKE, .weapon = Weapon::PROD, .number = 0};
    take_craft_order(shop.state, order);
    CHECK(shop.bench(0).making == Weapon::PROD);
    CHECK(shop.bench(0).next_order == 1);
    open_bench(shop.state, 1);
    take_craft_order(shop.state, order);
    CHECK(shop.bench(0).making == Weapon::NONE);
    CHECK(shop.bench(0).next_order == 1);

    // One the bench refused doesn't come true later either.
    shop.bench(0).parts = {};
    take_craft_order(shop.state, {.team = 1, .weapon = Weapon::PROD, .number = 1});
    CHECK(shop.bench(0).next_order == 2);
    shop.bench(0).parts = {9, 9, 9, 9};
    take_craft_order(shop.state, {.team = 1, .weapon = Weapon::PROD, .number = 1});
    CHECK(shop.bench(0).making == Weapon::NONE);

    // The numbers go round.
    shop.bench(0).next_order = 255;
    take_craft_order(shop.state, {.team = 1, .weapon = Weapon::PROD, .number = 255});
    CHECK(shop.bench(0).making == Weapon::PROD);
    CHECK(shop.bench(0).next_order == 0);

    shop.state.setup.bt.crafting.on = false;
    take_craft_order(shop.state, {.team = 1, .weapon = Weapon::PROD, .number = 0});
    CHECK(shop.bench(0).next_order == 0);
}

TEST_CASE("allies share a bench as they share their weapons", "[crafting]") {
    Workshop shop;
    shop.set_alliance(2, 0);
    shop.order(CraftAction::MAKE, Weapon::PROD, 2);
    CHECK(shop.bench(0).making == Weapon::PROD);
    CHECK(bench_of(shop.state, 1) == bench_of(shop.state, 2));
    CHECK(bench_of(shop.state, 1) == &shop.bench(0));
    CHECK(bench_of(shop.state, 0) == nullptr);
    CHECK(bench_of(shop.state, 3) == nullptr);
}

TEST_CASE("an order the bench can't take changes nothing, whatever stands in its way", "[crafting]") {
    Workshop shop;
    ammo_count(shop.state, 0, Weapon::BAZOOKA) = -1;
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::BAZOOKA) == CraftRefusal::ENDLESS);
    CHECK(shop.refusal(CraftAction::BREAK_DOWN, Weapon::BAZOOKA) == CraftRefusal::ENDLESS);
    CHECK(shop.refusal(CraftAction::BREAK_DOWN, Weapon::GRENADE) == CraftRefusal::NONE_LEFT);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::DONKEY) == CraftRefusal::TOO_FEW_PARTS);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::SKIP_GO) == CraftRefusal::NO_RECIPE);
    CHECK(shop.refusal(CraftAction::MAKE, weapon_kind(-4)) == CraftRefusal::NO_RECIPE);
    CHECK(shop.refusal(CraftAction::MAKE, weapon_kind(1000)) == CraftRefusal::NO_RECIPE);
    CHECK(shop.refusal(static_cast<CraftAction>(7), Weapon::GRENADE) == CraftRefusal::NO_RECIPE);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::GRENADE, 0) == CraftRefusal::OFF);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::GRENADE, 3) == CraftRefusal::OFF);
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::GRENADE) == CraftRefusal::NONE);

    BtState before = shop.state.bt;
    shop.order(CraftAction::MAKE, Weapon::DONKEY);
    // But the order's number.
    before.crafting.benches[0].next_order = 1;
    CHECK(shop.state.bt == before);
    take_craft_order(shop.state, {.team = 3, .weapon = Weapon::GRENADE});
    CHECK(shop.state.bt == before);

    shop.state.data.teams.teams[0].eliminated = 1;
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::GRENADE) == CraftRefusal::OFF);
    shop.state.data.teams.teams[0].eliminated = 0;
    shop.state.setup.bt.crafting.on = false;
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::GRENADE) == CraftRefusal::OFF);
}

TEST_CASE("under a roof the bench makes nothing that falls from the sky, but breaks it down", "[crafting]") {
    Workshop shop;
    weapon_def(shop.state.setup, Weapon::AIR_STRIKE).defined = 0;
    CHECK(craftable(shop.state, Weapon::AIR_STRIKE));
    shop.state.setup.has_border = true;
    CHECK_FALSE(craftable(shop.state, Weapon::AIR_STRIKE));
    CHECK_FALSE(craftable(shop.state, Weapon::DEMON_STRIKE));
    CHECK(craftable(shop.state, Weapon::GRENADE));
    CHECK_FALSE(craftable(shop.state, Weapon::SKIP_GO));
    CHECK(shop.refusal(CraftAction::MAKE, Weapon::AIR_STRIKE) == CraftRefusal::NO_RECIPE);
    ammo_count(shop.state, 0, Weapon::AIR_STRIKE) = 1;
    CHECK(shop.refusal(CraftAction::BREAK_DOWN, Weapon::AIR_STRIKE) == CraftRefusal::NONE);
}

TEST_CASE("a weapon a crate made endless stays so when the bench's own comes", "[crafting]") {
    Workshop shop;
    shop.order(CraftAction::MAKE, Weapon::GRENADE);
    ammo_count(shop.state, 0, Weapon::GRENADE) = -1;
    CHECK(open_bench(shop.state, 1) == Weapon::GRENADE);
    CHECK(ammo_count(shop.state, 0, Weapon::GRENADE) == -1);
    shop.state.setup.bt.crafting.on = false;
    shop.bench(0).making = Weapon::GRENADE;
    CHECK(open_bench(shop.state, 1) == Weapon::NONE);
}

TEST_CASE("crates of parts fall as often as the match has them, and take no draw where it has none", "[crafting]") {
    struct Case {
        bool on;
        PartSupply supply;
        int least;
        int most;
    };

    for (const Case& test : {Case{false, PartSupply::LOTS, 0, 0}, Case{true, PartSupply::NONE, 0, 0},
                             Case{true, PartSupply::FEW, 300, 700}, Case{true, PartSupply::SOME, 750, 1250},
                             Case{true, PartSupply::LOTS, 2200, 2800}}) {
        CAPTURE(test.on, static_cast<int>(test.supply));
        Workshop shop;
        shop.state.setup.bt.crafting = {.on = test.on, .part_crates = test.supply};
        const std::uint32_t random = shop.state.data.random.match_random;
        int due = 0;
        for (int turn = 0; turn < 10000; ++turn) {
            due += part_crate_due(shop.state) ? 1 : 0;
        }

        CHECK(due >= test.least);
        CHECK(due <= test.most);
        CHECK((shop.state.data.random.match_random == random) == (test.most == 0));
    }
}

TEST_CASE("a crate of parts always holds scrap, and the rarer a part the fewer crates hold it", "[crafting]") {
    Workshop shop;
    PartCounts crates{};
    std::set<std::int32_t> scraps;
    PartCounts taken = shop.bench(1).parts;
    for (int crate = 0; crate < 1000; ++crate) {
        const PartCounts parts = open_part_crate(shop.state, 2);
        scraps.insert(parts[0]);
        for (std::size_t part = 0; part < CRAFTING_PARTS; ++part) {
            crates[part] += parts[part] > 0 ? 1 : 0;
            taken[part] += parts[part];
        }
    }

    CHECK(crates[0] == 1000);
    CHECK(scraps == std::set<std::int32_t>{2, 3, 4, 5, 6, 7, 8});
    CHECK(crates[1] > 700);
    CHECK(crates[1] < 800);
    CHECK(crates[2] > 440);
    CHECK(crates[2] < 560);
    CHECK(crates[3] > 150);
    CHECK(crates[3] < 250);
    // They are its opener's alliance's.
    CHECK(shop.bench(1).parts == taken);
    CHECK(shop.bench(0).parts == PartCounts{8, 6, 2, 2});
}
