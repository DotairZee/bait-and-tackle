// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/training_page.hh>

#include <wh/game/missions/lessons.hh>
#include <wh/rmlui/page_values.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

using wh::app::lesson_chosen;
using wh::app::lesson_row_id;
using wh::app::training_card_values;
using wh::app::training_values;
using wh::app::TrainingShown;
using wh::game::Lesson;
using wh::rmlui::PageFields;
using wh::rmlui::PageRows;
using wh::rmlui::PageValues;

namespace {

const std::vector<Lesson> LESSONS{
    {.kind = wh::assets::MissionKind::TRAINING,
     .file_number = 1,
     .title = "Basic Training",
     .briefing = "Throw a grenade.",
     .has_computer_teams = false},
    {.kind = wh::assets::MissionKind::TRAINING,
     .file_number = 2,
     .title = "Shotgun",
     .briefing = "Two shots.",
     .has_computer_teams = false},
};

}  // namespace

TEST_CASE("the Training page asks for the game's folder while there is none", "[app]") {
    CHECK(training_values({}) == PageValues{{"rows", PageRows{}},
                                            {"listed", false},
                                            {"no_game", true},
                                            {"empty", false},
                                            {"team", std::string()},
                                            {"no_team", true},
                                            {"lit", std::string()},
                                            {"card", false},
                                            {"card_title", std::string()},
                                            {"card_briefing", std::string()},
                                            {"card_action", std::string()}});
}

TEST_CASE("the Training page lists a row a lesson, numbered from 1, each playing its row", "[app]") {
    const TrainingShown shown{.has_game = true, .lessons = LESSONS, .team_name = "Lessons"};
    const PageValues values = training_values(shown);
    CHECK(values.at("rows") == wh::rmlui::PageValue{PageRows{
                                   PageFields{{"title", std::string("Basic Training")},
                                              {"number", std::string("1")},
                                              {"action", std::string("training:play:0")}},
                                   PageFields{{"title", std::string("Shotgun")},
                                              {"number", std::string("2")},
                                              {"action", std::string("training:play:1")}},
                               }});
    CHECK(values.at("listed") == wh::rmlui::PageValue{true});
    CHECK(values.at("team") == wh::rmlui::PageValue{std::string("Lessons")});
    CHECK(values.at("no_team") == wh::rmlui::PageValue{false});
    CHECK(values.at("card") == wh::rmlui::PageValue{false});

    // A folder with no lesson says so.
    const PageValues empty = training_values({.has_game = true, .lessons = {}, .team_name = "Lessons"});
    CHECK(empty.at("empty") == wh::rmlui::PageValue{true});
    CHECK(empty.at("no_game") == wh::rmlui::PageValue{false});
}

TEST_CASE("the Training card shows the lit lesson, with a way to play it only with a team", "[app]") {
    const TrainingShown shown{.has_game = true, .lessons = LESSONS, .team_name = "Lessons"};
    CHECK(training_card_values(shown, std::size_t{1}) == PageValues{{"card", true},
                                                                    {"card_title", std::string("Shotgun")},
                                                                    {"card_briefing", std::string("Two shots.")},
                                                                    {"card_action", std::string("training:play:1")}});
    const TrainingShown no_team{.has_game = true, .lessons = LESSONS, .team_name = ""};
    CHECK(training_card_values(no_team, std::size_t{0}).at("card_action") == wh::rmlui::PageValue{std::string()});
    CHECK(training_card_values(shown, std::size_t{2}).at("card") == wh::rmlui::PageValue{false});
    CHECK(training_card_values(shown, std::nullopt).at("card") == wh::rmlui::PageValue{false});
}

TEST_CASE("a lesson row's action names its row, and nothing else does", "[app]") {
    CHECK(lesson_row_id(3) == "lesson-3");
    CHECK(lesson_chosen("training:play:0") == std::optional<std::size_t>(std::size_t{0}));
    CHECK(lesson_chosen("training:play:12") == std::optional<std::size_t>(std::size_t{12}));
    CHECK_FALSE(lesson_chosen("training:play:"));
    CHECK_FALSE(lesson_chosen("training:play:1x"));
    CHECK_FALSE(lesson_chosen("replays:play:1"));
}
