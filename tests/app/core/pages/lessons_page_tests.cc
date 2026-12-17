// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/lessons_page.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/game/missions/lesson_results.hh>
#include <wh/game/missions/lessons.hh>
#include <wh/rmlui/page_values.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using wh::app::lesson_card_values;
using wh::app::lesson_chosen;
using wh::app::lesson_row_id;
using wh::app::lessons_values;
using wh::app::LessonsShown;
using wh::app::mission_result_words;
using wh::app::training_result_words;
using wh::assets::Medal;
using wh::assets::MissionKind;
using wh::assets::Team;
using wh::assets::TeamUnlock;
using wh::game::Lesson;
using wh::game::MissionCounted;
using wh::game::TrainingCounted;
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

Lesson lesson(MissionKind kind, std::int32_t file_number) {
    return {.kind = kind,
            .file_number = file_number,
            .title = "Lesson",
            .briefing = {},
            .has_computer_teams = false,
            .winning_condition = 0};
}

// The words of a page's row: its status, and whether it is locked.
std::pair<std::string, bool> row_status(const PageValues& values, std::size_t row) {
    const auto& rows = std::get<PageRows>(values.at("rows"));
    const PageFields& fields = rows.at(row);
    return {std::get<std::string>(fields.at("status")), std::get<bool>(fields.at("locked"))};
}

std::string progress(const LessonsShown& shown, std::size_t row) {
    return std::get<std::string>(lesson_card_values(shown, row).at("card_progress"));
}

std::string action(const LessonsShown& shown, std::size_t row) {
    return std::get<std::string>(lesson_card_values(shown, row).at("card_action"));
}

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
                                           {"card_progress", std::string()},
                                           {"card_action", std::string()}});
}

TEST_CASE("the Training and Missions pages list a row a lesson or mission, numbered from 1, each playing its row",
          "[app]") {
    const LessonsShown shown{.has_game = true, .lessons = LESSONS, .team_name = "Lessons"};
    const PageValues values = lessons_values(shown);
    CHECK(values.at("rows") == wh::rmlui::PageValue{PageRows{
                                   PageFields{{"title", std::string("Basic Training")},
                                              {"number", std::string("1")},
                                              {"action", std::string("lesson:play:0")},
                                              {"status", std::string()},
                                              {"locked", false}},
                                   PageFields{{"title", std::string("Shotgun")},
                                              {"number", std::string("2")},
                                              {"action", std::string("lesson:play:1")},
                                              {"status", std::string()},
                                              {"locked", false}},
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
                                                                  {"card_progress", std::string()},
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

TEST_CASE("the Missions page tags each mission with the team's medal, or LOCKED, and says what opens it", "[app]") {
    const std::vector<Lesson> missions{lesson(MissionKind::MISSION, 0), lesson(MissionKind::MISSION, 1),
                                       lesson(MissionKind::MISSION, 2), lesson(MissionKind::MISSION, 40)};
    Team team;
    const LessonsShown shown{.has_game = true, .lessons = missions, .team_name = "Campaign", .team = &team};

    // Before basic training's first part, even the first mission is locked.
    CHECK(row_status(lessons_values(shown), 0) == std::pair<std::string, bool>("LOCKED", true));
    CHECK(progress(shown, 0) == "Pass the first part of basic training, lessons 1 to 3, to play the missions.");
    CHECK(action(shown, 0).empty());
    CHECK(progress(shown, 1) == "Win the missions before it to play this one.");

    team.training_medals.front() = 1;
    team.missions.at(0).medal = Medal::SILVER;
    team.missions.at(1).failed_attempts = 2;
    const PageValues values = lessons_values(shown);
    CHECK(row_status(values, 0) == std::pair<std::string, bool>("SILVER", false));
    CHECK(row_status(values, 1) == std::pair<std::string, bool>("", false));
    CHECK(row_status(values, 2) == std::pair<std::string, bool>("LOCKED", true));
    CHECK(progress(shown, 0) == "Won, with a Silver medal.");
    CHECK(progress(shown, 1) == "Not won yet: 2 failed attempts.");
    CHECK(action(shown, 1) == "lesson:play:1");
    team.missions.at(1).failed_attempts = 1;
    CHECK(progress(shown, 1) == "Not won yet: 1 failed attempt.");
    team.missions.at(1).failed_attempts = 0;
    CHECK(progress(shown, 1) == "Not won yet.");

    // Won as far as basic training's first part opens them, the next waits
    // for its second part.
    for (std::size_t mission = 0; mission < 12; ++mission) {
        team.missions.at(mission).medal = Medal::GOLD;
    }

    const std::vector<Lesson> twelfth{lesson(MissionKind::MISSION, 12)};
    const LessonsShown later{.has_game = true, .lessons = twelfth, .team_name = "Campaign", .team = &team};
    CHECK(progress(later, 0) == "Pass more of basic training under Training to play this one.");
    // A file past the team's missions is never locked, and tells nothing.
    CHECK(row_status(lessons_values(shown), 3) == std::pair<std::string, bool>("", false));
    CHECK(progress(shown, 3).empty());
}

TEST_CASE("the Training page locks basic training a part at a time, and shows an event's best time", "[app]") {
    const std::vector<Lesson> lessons{lesson(MissionKind::TRAINING, 1), lesson(MissionKind::TRAINING, 4),
                                      lesson(MissionKind::TRAINING, 11), lesson(MissionKind::TRAINING, 10)};
    Team team;
    const LessonsShown shown{.has_game = true, .lessons = lessons, .team_name = "Lessons", .team = &team};
    CHECK(row_status(lessons_values(shown), 0) == std::pair<std::string, bool>("", false));
    CHECK(row_status(lessons_values(shown), 1) == std::pair<std::string, bool>("LOCKED", true));
    CHECK(progress(shown, 0) == "Basic training: 0 of 3 parts passed.");
    CHECK(progress(shown, 1) == "Pass the lessons before it to play this one.");
    CHECK(progress(shown, 2) == "No time yet: the longer you last, the better the medal.");
    CHECK(progress(shown, 3).empty());

    team.training_medals.front() = 3;
    team.training_scores.at(1) = 120;
    CHECK(progress(shown, 0) == "Basic training is passed.");
    CHECK(progress(shown, 2) == "Best time: 120 seconds.");
    team.training_medals.at(1) = 1;
    CHECK(row_status(lessons_values(shown), 2) == std::pair<std::string, bool>("BRONZE", false));
    CHECK(progress(shown, 2) == "Best time: 120 seconds, for a Bronze medal.");
}

TEST_CASE("after a mission, the toast says won or failed, and what it gave", "[app]") {
    const auto failed = mission_result_words(
        "Mission", MissionCounted{.won = false, .medal = Medal::NONE, .unlocked = std::nullopt}, 3);
    CHECK(failed.heading == "Mission failed");
    CHECK(failed.name == "Mission");
    CHECK(failed.reason == "3 failed attempts at it so far.");
    CHECK(mission_result_words("Mission", MissionCounted{}, 1).reason == "1 failed attempt at it so far.");

    const auto won = mission_result_words(
        "Mission", MissionCounted{.won = true, .medal = Medal::GOLD, .unlocked = TeamUnlock::INDESTRUCTIBLE_LAND}, 0);
    CHECK(won.heading == "Mission complete");
    CHECK(won.reason == "A Gold medal. Unlocked the Indestructible Land option.");
    CHECK(mission_result_words(
              "Mission", MissionCounted{.won = true, .medal = Medal::NONE, .unlocked = TeamUnlock::WEAPON_EDITOR_03}, 0)
              .reason == "Unlocked a weapon editor setting.");
    CHECK(
        mission_result_words("Mission", MissionCounted{.won = true, .medal = Medal::NONE, .unlocked = std::nullopt}, 0)
            .reason == "No better medal than before.");
}

TEST_CASE("after a training lesson, the toast says passed or the time, and what it gave", "[app]") {
    CHECK_FALSE(training_result_words("Lesson", 1, TrainingCounted{}).has_value());

    TrainingCounted passed;
    passed.counted = true;
    passed.passed = true;
    passed.stage = std::int8_t{1};
    auto words = training_result_words("Lesson", 3, passed);
    REQUIRE(words.has_value());
    CHECK(words.value().heading == "Lesson passed");
    CHECK(words.value().reason == "Basic training: 1 of 3 parts passed.");

    passed.stage = std::int8_t{3};
    passed.unlocked = TeamUnlock::BLOOD;
    words = training_result_words("Lesson", 9, passed);
    REQUIRE(words.has_value());
    CHECK(words.value().reason == "Basic training is passed: the missions are open. Unlocked the Blood option.");

    TrainingCounted missed;
    missed.counted = true;
    words = training_result_words("Lesson", 2, missed);
    REQUIRE(words.has_value());
    CHECK(words.value().heading == "Lesson not passed");
    CHECK(words.value().reason.empty());

    TrainingCounted event;
    event.counted = true;
    event.seconds = 95;
    event.best = true;
    event.medal = Medal::BRONZE;
    words = training_result_words("Event", 11, event);
    REQUIRE(words.has_value());
    CHECK(words.value().heading == "Training over");
    CHECK(words.value().reason == "95 seconds, your best. A Bronze medal.");
    event.best = false;
    event.medal = Medal::NONE;
    CHECK(training_result_words("Event", 11, event).value().reason == "95 seconds.");
    event.medal = Medal::GOLD;
    event.unlocked = TeamUnlock::GOD_WORMS;
    event.best = true;
    CHECK(training_result_words("Event", 13, event).value().reason ==
          "95 seconds, your best. A Gold medal. Unlocked the God Worms option.");
    event.unlocked = TeamUnlock::SHEEP_HEAVEN;
    CHECK(training_result_words("Event", 13, event).value().reason ==
          "95 seconds, your best. A Gold medal. Unlocked the Sheep Heaven option.");
    event.medal = Medal::SILVER;
    event.unlocked = std::nullopt;
    CHECK(training_result_words("Event", 13, event).value().reason == "95 seconds, your best. A Silver medal.");
}
