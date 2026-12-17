// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/deathmatch_page.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/game/missions/deathmatch.hh>
#include <wh/rmlui/page_values.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using wh::app::deathmatch_card_values;
using wh::app::deathmatch_chosen;
using wh::app::deathmatch_result_words;
using wh::app::deathmatch_row_id;
using wh::app::deathmatch_values;
using wh::app::DeathmatchShown;
using wh::app::DeathmatchTeam;
using wh::assets::Team;
using wh::assets::TeamStatistic;
using wh::assets::TeamUnlock;
using wh::game::DeathmatchCounted;
using wh::game::DeathmatchOutcome;
using wh::rmlui::PageFields;
using wh::rmlui::PageRows;
using wh::rmlui::PageValue;
using wh::rmlui::PageValues;

namespace {

Team ranked(const std::string& name, std::int8_t rank) {
    Team team;
    team.name = wh::assets::make_team_name(name);
    team.deathmatch_rank = rank;
    return team;
}

std::vector<std::string> rank_names() {
    std::vector<std::string> names(wh::game::DEATHMATCH_STEPS);
    names.front() = "Fodder";
    names.at(1) = "Grunt";
    return names;
}

std::string card_text(const DeathmatchShown& shown, std::size_t row, const std::string& name) {
    return std::get<std::string>(deathmatch_card_values(shown, row).at(name));
}

}  // namespace

TEST_CASE("the Deathmatch page asks for the game's folder while there is none", "[app]") {
    CHECK(deathmatch_values({}) == PageValues{{"rows", PageRows{}},
                                              {"listed", false},
                                              {"no_game", true},
                                              {"no_team", false},
                                              {"lit", std::string()},
                                              {"card", false},
                                              {"card_title", std::string()},
                                              {"card_rank", std::string()},
                                              {"card_record", std::string()},
                                              {"card_next", std::string()},
                                              {"card_action", std::string()}});
    CHECK(deathmatch_values({.has_game = true, .teams = {}, .rank_names = {}}).at("no_team") == PageValue{true});
}

TEST_CASE("the Deathmatch page lists a row a team, with its rank's name and its rank out of 40", "[app]") {
    const std::vector<DeathmatchTeam> teams{{.place = 0, .team = ranked("Alpha", 0)},
                                            {.place = 3, .team = ranked("Beta", 3)}};
    const std::vector<std::string> names = rank_names();
    const PageValues values = deathmatch_values({.has_game = true, .teams = teams, .rank_names = names});
    CHECK(values.at("rows") == PageValue{PageRows{
                                   PageFields{{"title", std::string("Alpha")},
                                              {"rank", std::string("Fodder")},
                                              {"number", std::string("0 of 40")},
                                              {"action", std::string("deathmatch:play:0")}},
                                   PageFields{{"title", std::string("Beta")},
                                              {"rank", std::string("Grunt")},
                                              {"number", std::string("3 of 40")},
                                              {"action", std::string("deathmatch:play:1")}},
                               }});
    CHECK(values.at("listed") == PageValue{true});
    CHECK(values.at("card") == PageValue{false});
}

TEST_CASE("the Deathmatch card shows the lit team's rank, record and next match, which it plays", "[app]") {
    Team played = ranked("Alpha", 2);
    played.statistics.at(std::to_underlying(TeamStatistic::GAMES_WON)).deathmatch = 3;
    played.statistics.at(std::to_underlying(TeamStatistic::GAMES_LOST)).deathmatch = 1;
    played.statistics.at(std::to_underlying(TeamStatistic::KILLS)).deathmatch = 1;
    const std::vector<DeathmatchTeam> teams{{.place = 0, .team = played},
                                            {.place = 1, .team = ranked("Beta", 13)},
                                            {.place = 2, .team = ranked("Gamma", 40)}};
    const std::vector<std::string> names = rank_names();
    const DeathmatchShown shown{.has_game = true, .teams = teams, .rank_names = names};

    CHECK(card_text(shown, 0, "card_title") == "Alpha");
    CHECK(card_text(shown, 0, "card_rank") == "Rank 2 of 40: Grunt");
    CHECK(card_text(shown, 0, "card_record") == "Won 3, lost 1, with 1 kill.");
    CHECK(card_text(shown, 0, "card_next") ==
          "Next: 8 worms against 3 computer teams on one side: level 1 with 2 worms, level 1 with 1 worm and level 1 "
          "with 1 worm.");
    CHECK(card_text(shown, 0, "card_action") == "deathmatch:play:0");
    CHECK(card_text(shown, 1, "card_record") == "No deathmatch played yet.");
    CHECK(card_text(shown, 1, "card_next") ==
          "Next: 8 worms against 2 computer teams on one side: level 3 with 6 worms and level 1 with 4 worms.");
    // A rank without a name is said by its number alone.
    CHECK(card_text(shown, 2, "card_rank") == "Rank 40 of 40");
    CHECK(deathmatch_card_values(shown, std::size_t{3}).at("card") == PageValue{false});
}

TEST_CASE("the Deathmatch toast says won, lost or left, and the rank up or down from before", "[app]") {
    const std::vector<std::string> names = rank_names();
    const auto won = deathmatch_result_words(
        "Alpha", {.outcome = DeathmatchOutcome::WON, .rank_before = 0, .rank = 2, .unlocked = std::nullopt}, names);
    CHECK(won.heading == "Deathmatch won");
    CHECK(won.name == "Alpha");
    CHECK(won.reason == "Rank 2 of 40: Grunt. Up from 0.");

    const auto lost = deathmatch_result_words(
        "Alpha", {.outcome = DeathmatchOutcome::LOST, .rank_before = 1, .rank = 0, .unlocked = std::nullopt}, names);
    CHECK(lost.heading == "Deathmatch lost");
    CHECK(lost.reason == "Rank 0 of 40: Fodder. Down from 1.");

    const auto left = deathmatch_result_words(
        "Alpha", {.outcome = DeathmatchOutcome::QUIT, .rank_before = 0, .rank = 0, .unlocked = std::nullopt}, names);
    CHECK(left.heading == "Deathmatch left");
    CHECK(left.reason == "Rank 0 of 40: Fodder.");

    const DeathmatchCounted top{
        .outcome = DeathmatchOutcome::WON, .rank_before = 38, .rank = 40, .unlocked = TeamUnlock::GOD_WORMS};
    CHECK(deathmatch_result_words("Alpha", top, names).reason ==
          "Rank 40 of 40. Up from 38. Unlocked the God Worms option.");
}

TEST_CASE("a Deathmatch row's action names its row, and nothing else does", "[app]") {
    CHECK(deathmatch_row_id(2) == "deathmatch-2");
    CHECK(deathmatch_chosen("deathmatch:play:0") == std::optional<std::size_t>(std::size_t{0}));
    CHECK(deathmatch_chosen("deathmatch:play:11") == std::optional<std::size_t>(std::size_t{11}));
    CHECK_FALSE(deathmatch_chosen("deathmatch:play:"));
    CHECK_FALSE(deathmatch_chosen("deathmatch:play:1x"));
    CHECK_FALSE(deathmatch_chosen("lesson:play:1"));
}
