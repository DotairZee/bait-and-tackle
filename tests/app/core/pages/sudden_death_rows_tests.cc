// SPDX-License-Identifier: GPL-3.0-or-later
// The sudden death rows' steps and words (pages/sudden_death_rows.hh).
#include <pages/sudden_death_rows.hh>

#include <wh/match_setup/quick_options.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/bt_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using wh::app::stepped;
using wh::app::sudden_death_cards;
using wh::app::sudden_death_step;
using wh::app::sudden_death_text;
using wh::app::sudden_death_values;
using wh::app::SuddenDeathRow;
using wh::app::SuddenDeathStep;
using wh::match_setup::StepWay;
using wh::rmlui::PageValue;
using wh::sim::SuddenDeathRule;
using wh::sim::SuddenDeathStart;

namespace {

constexpr SuddenDeathStep NEXT_START{.row = SuddenDeathRow::START, .way = StepWay::UP};

PageValue text(std::string_view words) { return std::string(words); }

}  // namespace

TEST_CASE("a sudden death action names its row and the way", "[app][sudden death]") {
    CHECK(sudden_death_step("sudden-death:start:up") == NEXT_START);
    CHECK(sudden_death_step("sudden-death:turns:down") ==
          SuddenDeathStep{.row = SuddenDeathRow::TURNS, .way = StepWay::DOWN});
    CHECK(sudden_death_step("sudden-death:water:up") ==
          SuddenDeathStep{.row = SuddenDeathRow::WATER, .way = StepWay::UP});
    for (const std::string_view other :
         {"sudden-death:", "sudden-death:start", "sudden-death:start:", "sudden-death:x:up", "sudden-death:start:on",
          "rule:sudden-death:up", "lobby:sudden-death"}) {
        CAPTURE(other);
        CHECK_FALSE(sudden_death_step(other).has_value());
    }
}

TEST_CASE("the start goes round WA's round time and the five others, each count beginning from its own",
          "[app][sudden death]") {
    SuddenDeathRule rule;
    std::vector<std::string> names;
    names.reserve(wh::sim::SUDDEN_DEATH_STARTS);
    for (std::size_t step = 0; step < wh::sim::SUDDEN_DEATH_STARTS; ++step) {
        names.push_back(sudden_death_text(rule));
        rule = stepped(rule, NEXT_START);
    }

    CHECK(names == std::vector<std::string>{"Round time", "Time per worm", "3 turns a worm", "10 turns a team",
                                            "Softened time", "Stalemate"});
    // Back on WA's, it is WA's rule again.
    CHECK(rule == SuddenDeathRule{});
    CHECK(stepped(rule, {.row = SuddenDeathRow::START, .way = StepWay::DOWN}) ==
          SuddenDeathRule{.start = SuddenDeathStart::STALEMATE, .turns = 2});
}

TEST_CASE("the turns step from 1 to 20 and round, and only where they count", "[app][sudden death]") {
    constexpr SuddenDeathStep MORE{.row = SuddenDeathRow::TURNS, .way = StepWay::UP};
    constexpr SuddenDeathStep FEWER{.row = SuddenDeathRow::TURNS, .way = StepWay::DOWN};
    SuddenDeathRule rule{.start = SuddenDeathStart::WORM_TURNS, .turns = 19};
    rule = stepped(rule, MORE);
    CHECK(rule.turns == 20);
    rule = stepped(rule, MORE);
    CHECK(rule.turns == 1);
    CHECK(stepped(rule, FEWER).turns == 20);
    CHECK(stepped(SuddenDeathRule{}, MORE) == SuddenDeathRule{});
}

TEST_CASE("the water's timing turns over and stays as the start steps", "[app][sudden death]") {
    const SuddenDeathRule rule = stepped({}, {.row = SuddenDeathRow::WATER, .way = StepWay::DOWN});
    CHECK(rule == SuddenDeathRule{.water_by_round = true});
    CHECK(stepped(rule, NEXT_START).water_by_round);
    CHECK(sudden_death_values(rule).at("water_timing") == text("After all teams"));
    CHECK(sudden_death_values({}).at("water_timing") == text("Every turn"));
}

TEST_CASE("the turns' row shows only for a start that counts them, and says for whom", "[app][sudden death]") {
    const auto plain = sudden_death_values({.start = SuddenDeathStart::SOFT_TIME});
    CHECK(plain.at("sudden_death_counts") == PageValue{false});
    CHECK(plain.at("sudden_death_turns") == text(""));
    const auto counted = sudden_death_values({.start = SuddenDeathStart::STALEMATE, .turns = 2});
    CHECK(counted.at("sudden_death_counts") == PageValue{true});
    CHECK(counted.at("sudden_death_turns") == text("2 for each team"));

    SuddenDeathRule rule;
    std::vector<std::string> helps;
    helps.reserve(wh::sim::SUDDEN_DEATH_STARTS);
    for (std::size_t step = 0; step < wh::sim::SUDDEN_DEATH_STARTS; ++step) {
        const auto cards = sudden_death_cards(rule, "SUDDEN DEATH OPTIONS");
        REQUIRE(cards.size() == 3);
        helps.push_back(std::get<std::string>(cards[0].at("help")));
        CHECK(std::get<std::string>(cards[1].at("help")).empty() == (rule.turns == 0));
        CHECK(std::get<std::string>(cards[2].at("key")) == "water-timing");
        for (std::size_t before = 0; before < step; ++before) {
            CHECK(helps[before] != helps[step]);
        }

        rule = stepped(rule, NEXT_START);
    }
}
