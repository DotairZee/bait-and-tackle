// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/lessons_page.hh>

#include <wh/game/missions/lessons.hh>
#include <wh/rmlui/page_values.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

using wh::app::lesson_card_values;
using wh::app::lesson_chosen;
using wh::app::lesson_row_id;
using wh::app::lessons_values;
using wh::app::LessonsShown;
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

TEST_CASE("the Training and Missions pages ask for the game's folder while there is none", "[app]") {
    CHECK(lessons_values({}) == PageValues{{"rows", PageRows{}},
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

TEST_CASE("the Training and Missions pages list a row a lesson or mission, numbered from 1, each playing its row",
          "[app]") {
    const LessonsShown shown{.has_game = true, .lessons = LESSONS, .team_name = "Lessons"};
    const PageValues values = lessons_values(shown);
    CHECK(values.at("rows") == wh::rmlui::PageValue{PageRows{
                                   PageFields{{"title", std::string("Basic Training")},
                                              {"number", std::string("1")},
                                              {"action", std::string("lesson:play:0")}},
                                   PageFields{{"title", std::string("Shotgun")},
                                              {"number", std::string("2")},
                                              {"action", std::string("lesson:play:1")}},
                               }});
    CHECK(values.at("listed") == wh::rmlui::PageValue{true});
    CHECK(values.at("team") == wh::rmlui::PageValue{std::string("Lessons")});
    CHECK(values.at("no_team") == wh::rmlui::PageValue{false});
    CHECK(values.at("card") == wh::rmlui::PageValue{false});

    // A folder with no lesson says so.
    const PageValues empty = lessons_values({.has_game = true, .lessons = {}, .team_name = "Lessons"});
    CHECK(empty.at("empty") == wh::rmlui::PageValue{true});
    CHECK(empty.at("no_game") == wh::rmlui::PageValue{false});
}

TEST_CASE("the pages' card shows the lit lesson or mission, with a way to play it only with a team", "[app]") {
    const LessonsShown shown{.has_game = true, .lessons = LESSONS, .team_name = "Lessons"};
    CHECK(lesson_card_values(shown, std::size_t{1}) == PageValues{{"card", true},
                                                                  {"card_title", std::string("Shotgun")},
                                                                  {"card_briefing", std::string("Two shots.")},
                                                                  {"card_action", std::string("lesson:play:1")}});
    const LessonsShown no_team{.has_game = true, .lessons = LESSONS, .team_name = ""};
    CHECK(lesson_card_values(no_team, std::size_t{0}).at("card_action") == wh::rmlui::PageValue{std::string()});
    CHECK(lesson_card_values(shown, std::size_t{2}).at("card") == wh::rmlui::PageValue{false});
    CHECK(lesson_card_values(shown, std::nullopt).at("card") == wh::rmlui::PageValue{false});
}

TEST_CASE("a lesson row's action names its row, and nothing else does", "[app]") {
    CHECK(lesson_row_id(3) == "lesson-3");
    CHECK(lesson_chosen("lesson:play:0") == std::optional<std::size_t>(std::size_t{0}));
    CHECK(lesson_chosen("lesson:play:12") == std::optional<std::size_t>(std::size_t{12}));
    CHECK_FALSE(lesson_chosen("lesson:play:"));
    CHECK_FALSE(lesson_chosen("lesson:play:1x"));
    CHECK_FALSE(lesson_chosen("replays:play:1"));
}
