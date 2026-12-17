// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's and a training lesson's result, as WA.exe's mission and
// training screens judge it and count it into the team that played it, and
// which missions and lessons the team may start.
#include <wh/assets/game_files/team.hh>
#include <wh/game/missions/lesson_results.hh>
#include <wh/sim/match/round_results.hh>
#include <wh/sim/messages/player_command.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using wh::assets::Medal;
using wh::assets::Team;
using wh::assets::TeamFile;
using wh::assets::TeamUnlock;
using wh::game::count_mission;
using wh::game::count_training;
using wh::game::lesson_open;
using wh::game::LessonEnd;
using wh::game::mission_open;
using wh::game::mission_won;
using wh::game::next_mission;
using wh::sim::EndState;
using wh::sim::TeamResults;
using wh::sim::WormResults;

namespace {

constexpr std::int32_t ELIMINATED_FOE = 0;
constexpr std::int32_t GAME_OVER = 1;
constexpr std::int32_t ALLY_STANDS = 2;
constexpr std::int32_t SCRIPT_ENDS = 3;
constexpr std::int32_t NEVER = -1;
constexpr std::uint32_t MS_A_SECOND = 1000;

// A team of one worm with `health`, eliminated or not.
TeamResults team(std::int32_t health, std::uint32_t eliminated = 0) {
    WormResults worm;
    worm.health = health;
    return {.worms = {worm}, .eliminated = eliminated, .panel_figure = 0};
}

// The player's team and one foe's, the foe in alliance 1.
LessonEnd ended(EndState state, const TeamResults& player, const TeamResults& foe) {
    LessonEnd end;
    end.results.end_state = state;
    end.results.teams = {player, foe};
    end.alliances = {0, 1};
    return end;
}

LessonEnd timed(EndState state, std::uint32_t seconds) {
    LessonEnd end = ended(state, team(100), team(0, 1));
    end.results.match_time_ms = seconds * MS_A_SECOND;
    return end;
}

TeamFile one_team() {
    TeamFile file;
    file.teams.resize(1);
    return file;
}

std::uint8_t& attempts(TeamFile& file, std::size_t mission) {
    return file.teams.at(0).missions.at(mission).failed_attempts;
}

Medal medal(const TeamFile& file, std::size_t mission) { return file.teams.at(0).missions.at(mission).medal; }

}  // namespace

TEST_CASE("a mission is won by its winning condition, once its round ended with the player's team in it",
          "[lesson-results]") {
    const LessonEnd foe_out = ended(EndState::ROUND_OVER, team(100), team(0, 1));
    CHECK(mission_won(foe_out, ELIMINATED_FOE));
    CHECK_FALSE(mission_won(ended(EndState::ROUND_OVER, team(100), team(50)), ELIMINATED_FOE));
    // A team with health left but eliminated doesn't stand; nor one at no
    // health that isn't.
    CHECK(mission_won(ended(EndState::ROUND_OVER, team(100), team(50, 2)), ELIMINATED_FOE));
    CHECK(mission_won(ended(EndState::ROUND_OVER, team(100), team(0)), ELIMINATED_FOE));

    CHECK(mission_won(ended(EndState::GAME_OVER, team(100), team(50)), GAME_OVER));
    CHECK_FALSE(mission_won(foe_out, GAME_OVER));

    CHECK(mission_won(foe_out, ALLY_STANDS));
    CHECK_FALSE(mission_won(ended(EndState::GAME_OVER, team(100), team(0, 1)), ALLY_STANDS));
    CHECK_FALSE(mission_won(ended(EndState::ROUND_OVER, team(0), team(0, 1)), ALLY_STANDS));

    CHECK(mission_won(ended(EndState::ENDED_BY_SCRIPT, team(100), team(50)), SCRIPT_ENDS));
    CHECK_FALSE(mission_won(foe_out, SCRIPT_ENDS));

    CHECK_FALSE(mission_won(foe_out, NEVER));
}

TEST_CASE("a mission isn't won while playing, quit, drawn, at a fault, or with the player's team out",
          "[lesson-results]") {
    for (const EndState state : {EndState::PLAYING, EndState::QUIT, EndState::DRAW, EndState::FAULT,
                                 EndState::UNKNOWN_7, EndState::PLAYBACK_SETTLED, EndState::UNKNOWN_9}) {
        CHECK_FALSE(mission_won(ended(state, team(100), team(0, 1)), ELIMINATED_FOE));
    }

    CHECK_FALSE(mission_won(ended(EndState::ROUND_OVER, team(100, 1), team(0, 1)), ELIMINATED_FOE));
    // Only an elimination of 1 counts the player's team out.
    CHECK(mission_won(ended(EndState::ROUND_OVER, team(100, 2), team(0, 1)), ELIMINATED_FOE));
    // With no teams at all, only the end state judges.
    LessonEnd bare;
    bare.results.end_state = EndState::GAME_OVER;
    CHECK_FALSE(mission_won(bare, SCRIPT_ENDS));
    CHECK(mission_won(bare, GAME_OVER));
}

TEST_CASE("a team outside the player's alliance keeps a mission won by elimination unwon", "[lesson-results]") {
    LessonEnd end = ended(EndState::ROUND_OVER, team(100), team(0, 1));
    end.results.teams.push_back(team(30));
    end.alliances.push_back(0);
    CHECK(mission_won(end, ELIMINATED_FOE));
    end.alliances.back() = 2;
    CHECK_FALSE(mission_won(end, ELIMINATED_FOE));
    // A team the roster has no alliance for is in the player's.
    end.alliances.pop_back();
    CHECK(mission_won(end, ELIMINATED_FOE));
}

TEST_CASE("a lost mission counts a failed attempt, up to 127", "[lesson-results]") {
    TeamFile file = one_team();
    const auto counted = count_mission(file, 0, 4, false);
    CHECK_FALSE(counted.won);
    CHECK(counted.medal == Medal::NONE);
    CHECK(attempts(file, 4) == 1);
    CHECK(file.missions_won == 0);

    attempts(file, 4) = 0x7F;
    (void)count_mission(file, 0, 4, false);
    CHECK(attempts(file, 4) == 0x7F);
}

TEST_CASE("a won mission's medal goes by the failed attempts before it", "[lesson-results]") {
    TeamFile file = one_team();
    auto counted = count_mission(file, 0, 1, true);
    CHECK(counted.medal == Medal::GOLD);
    CHECK(medal(file, 1) == Medal::GOLD);
    CHECK(file.missions_won == 2);

    attempts(file, 2) = 3;
    counted = count_mission(file, 0, 2, true);
    CHECK(counted.medal == Medal::SILVER);
    CHECK(attempts(file, 2) == 0);

    attempts(file, 5) = 4;
    CHECK(count_mission(file, 0, 5, true).medal == Medal::BRONZE);
    CHECK(file.missions_won == 6);

    // Winning an earlier mission keeps the missions won.
    CHECK(count_mission(file, 0, 0, true).medal == Medal::GOLD);
    CHECK(file.missions_won == 6);
}

TEST_CASE("a won mission gives no medal worse than or equal to the one it has", "[lesson-results]") {
    TeamFile file = one_team();
    file.teams.at(0).missions.at(1).medal = Medal::SILVER;
    attempts(file, 1) = 2;
    CHECK(count_mission(file, 0, 1, true).medal == Medal::NONE);
    CHECK(medal(file, 1) == Medal::SILVER);
    CHECK(attempts(file, 1) == 0);

    file.teams.at(0).missions.at(1).medal = Medal::BRONZE;
    attempts(file, 1) = 9;
    CHECK(count_mission(file, 0, 1, true).medal == Medal::NONE);
    CHECK(medal(file, 1) == Medal::BRONZE);

    attempts(file, 1) = 1;
    CHECK(count_mission(file, 0, 1, true).medal == Medal::SILVER);

    // Gold stays, even at no failed attempts.
    file.teams.at(0).missions.at(1).medal = Medal::GOLD;
    CHECK(count_mission(file, 0, 1, true).medal == Medal::NONE);
    CHECK(medal(file, 1) == Medal::GOLD);
}

TEST_CASE("winning missions 3, 7, 12, 15, 19, 24 and 32 grants their unlocks, once", "[lesson-results]") {
    const std::vector<std::pair<std::int32_t, TeamUnlock>> unlocks{
        {3, TeamUnlock::WEAPON_EDITOR_03},  {7, TeamUnlock::WEAPON_EDITOR_07},  {12, TeamUnlock::WEAPON_EDITOR_04},
        {15, TeamUnlock::WEAPON_EDITOR_05}, {19, TeamUnlock::WEAPON_EDITOR_06}, {24, TeamUnlock::INDESTRUCTIBLE_LAND},
        {32, TeamUnlock::WEAPON_EDITOR_11},
    };
    TeamFile file = one_team();
    for (const auto& [mission, unlock] : unlocks) {
        CHECK(count_mission(file, 0, mission, true).unlocked == unlock);
        CHECK(file.unlocks.has(unlock));
        CHECK_FALSE(count_mission(file, 0, mission, true).unlocked.has_value());
    }

    CHECK(file.missions_won == 33);
    CHECK_FALSE(count_mission(file, 0, 4, true).unlocked.has_value());
    // A lost mission grants nothing.
    TeamFile lost = one_team();
    CHECK_FALSE(count_mission(lost, 0, 3, false).unlocked.has_value());
    CHECK_FALSE(lost.unlocks.has(TeamUnlock::WEAPON_EDITOR_03));
}

TEST_CASE("basic training's lessons pass only when their script ends the round, and move its stage on",
          "[lesson-results]") {
    TeamFile file = one_team();
    std::int8_t& stage = file.teams.at(0).training_medals.front();

    auto counted = count_training(file, 0, 3, timed(EndState::ROUND_OVER, 1));
    CHECK(counted.counted);
    CHECK_FALSE(counted.passed);
    CHECK(stage == 0);

    counted = count_training(file, 0, 2, timed(EndState::ENDED_BY_SCRIPT, 1));
    CHECK(counted.passed);
    CHECK_FALSE(counted.stage.has_value());

    counted = count_training(file, 0, 3, timed(EndState::ENDED_BY_SCRIPT, 1));
    CHECK(counted.stage == std::optional<std::int8_t>(std::int8_t{1}));
    CHECK(stage == 1);
    // Passed again, it stays.
    CHECK_FALSE(count_training(file, 0, 3, timed(EndState::ENDED_BY_SCRIPT, 1)).stage.has_value());

    CHECK(count_training(file, 0, 6, timed(EndState::ENDED_BY_SCRIPT, 1)).stage ==
          std::optional<std::int8_t>(std::int8_t{2}));
    CHECK(stage == 2);

    counted = count_training(file, 0, 9, timed(EndState::ENDED_BY_SCRIPT, 1));
    CHECK(counted.stage == std::optional<std::int8_t>(std::int8_t{3}));
    CHECK(counted.unlocked == TeamUnlock::BLOOD);
    CHECK(counted.medal == Medal::NONE);
    CHECK(stage == 3);
    CHECK(file.unlocks.has(TeamUnlock::BLOOD));

    counted = count_training(file, 0, 9, timed(EndState::ENDED_BY_SCRIPT, 1));
    CHECK_FALSE(counted.stage.has_value());
    CHECK_FALSE(counted.unlocked.has_value());
    // A stage past lesson 6's stays.
    CHECK_FALSE(count_training(file, 0, 6, timed(EndState::ENDED_BY_SCRIPT, 1)).stage.has_value());
    CHECK(stage == 3);
}

TEST_CASE("a training lesson counts nothing unless its round ended with the player's team in it", "[lesson-results]") {
    for (const EndState state : {EndState::PLAYING, EndState::QUIT, EndState::DRAW}) {
        TeamFile file = one_team();
        CHECK_FALSE(count_training(file, 0, 3, timed(state, 300)).counted);
        CHECK_FALSE(count_training(file, 0, 11, timed(state, 300)).counted);
        CHECK(file == one_team());
    }

    TeamFile file = one_team();
    LessonEnd out = timed(EndState::ENDED_BY_SCRIPT, 300);
    out.results.teams.front().eliminated = 1;
    CHECK_FALSE(count_training(file, 0, 11, out).counted);
    CHECK_FALSE(count_training(file, 0, 11, LessonEnd{}).counted);
    // A file number that is neither basic training nor an event counts
    // nothing more.
    const auto counted = count_training(file, 0, 10, timed(EndState::ROUND_OVER, 300));
    CHECK(counted.counted);
    CHECK_FALSE(counted.best);
    CHECK(file == one_team());
}

TEST_CASE("a training event keeps the team's longest time and the medal it reaches", "[lesson-results]") {
    TeamFile file = one_team();
    Team& team = file.teams.at(0);

    auto counted = count_training(file, 0, 11, timed(EndState::ROUND_OVER, 89));
    CHECK(counted.seconds == 89);
    CHECK(counted.best);
    CHECK(counted.medal == Medal::NONE);
    CHECK(team.training_scores.at(1) == 89);

    counted = count_training(file, 0, 11, timed(EndState::GAME_OVER, 90));
    CHECK(counted.medal == Medal::BRONZE);
    CHECK(team.training_medals.at(1) == 1);

    // No longer: nothing changes.
    counted = count_training(file, 0, 11, timed(EndState::GAME_OVER, 90));
    CHECK_FALSE(counted.best);
    CHECK(counted.medal == Medal::NONE);

    CHECK(count_training(file, 0, 11, timed(EndState::GAME_OVER, 150)).medal == Medal::SILVER);
    CHECK(count_training(file, 0, 11, timed(EndState::GAME_OVER, 160)).medal == Medal::NONE);
    counted = count_training(file, 0, 11, timed(EndState::GAME_OVER, 210));
    CHECK(counted.medal == Medal::GOLD);
    CHECK(counted.unlocked == TeamUnlock::WEAPON_EDITOR_10);
    CHECK(team.training_medals.at(1) == 3);
    counted = count_training(file, 0, 11, timed(EndState::GAME_OVER, 400));
    CHECK(counted.best);
    CHECK(counted.medal == Medal::NONE);
    CHECK_FALSE(counted.unlocked.has_value());
    CHECK(team.training_scores.at(1) == 400);
}

TEST_CASE("a longer time with a worse medal than the team's keeps its medal", "[lesson-results]") {
    TeamFile file = one_team();
    Team& team = file.teams.at(0);
    team.training_medals.at(2) = 2;
    CHECK(count_training(file, 0, 12, timed(EndState::ROUND_OVER, 80)).medal == Medal::NONE);
    CHECK(team.training_medals.at(2) == 2);
    CHECK(count_training(file, 0, 12, timed(EndState::ROUND_OVER, 120)).medal == Medal::NONE);
    CHECK(team.training_medals.at(2) == 2);
}

TEST_CASE("each training event's medals and gold unlock", "[lesson-results]") {
    struct Event {
        std::int32_t file_number;
        std::uint32_t gold, silver, bronze;
        std::optional<TeamUnlock> unlock;
    };

    const std::vector<Event> events{
        {.file_number = 11, .gold = 210, .silver = 150, .bronze = 90, .unlock = TeamUnlock::WEAPON_EDITOR_10},
        {.file_number = 12, .gold = 150, .silver = 120, .bronze = 80, .unlock = TeamUnlock::WEAPON_EDITOR_11},
        {.file_number = 13, .gold = 270, .silver = 180, .bronze = 90, .unlock = TeamUnlock::GOD_WORMS},
        {.file_number = 14, .gold = 210, .silver = 150, .bronze = 80, .unlock = TeamUnlock::WEAPON_EDITOR_09},
        {.file_number = 15, .gold = 150, .silver = 120, .bronze = 90, .unlock = TeamUnlock::INDESTRUCTIBLE_LAND},
    };
    for (const Event& event : events) {
        TeamFile file = one_team();
        CHECK(count_training(file, 0, event.file_number, timed(EndState::ROUND_OVER, event.bronze - 1)).medal ==
              Medal::NONE);
        CHECK(count_training(file, 0, event.file_number, timed(EndState::ROUND_OVER, event.bronze)).medal ==
              Medal::BRONZE);
        CHECK(count_training(file, 0, event.file_number, timed(EndState::ROUND_OVER, event.silver - 1)).medal ==
              Medal::NONE);
        CHECK(count_training(file, 0, event.file_number, timed(EndState::ROUND_OVER, event.silver)).medal ==
              Medal::SILVER);
        CHECK(count_training(file, 0, event.file_number, timed(EndState::ROUND_OVER, event.gold - 1)).medal ==
              Medal::NONE);
        const auto gold = count_training(file, 0, event.file_number, timed(EndState::ROUND_OVER, event.gold));
        CHECK(gold.medal == Medal::GOLD);
        CHECK(gold.unlocked == event.unlock);
    }
}

TEST_CASE("the sixth training event gives gold at any longer time, and no unlock", "[lesson-results]") {
    TeamFile file = one_team();
    const auto counted = count_training(file, 0, 16, timed(EndState::ROUND_OVER, 1));
    CHECK(counted.medal == Medal::GOLD);
    CHECK_FALSE(counted.unlocked.has_value());
    CHECK(file.teams.at(0).training_medals.at(6) == 3);
    CHECK(file.teams.at(0).training_scores.at(6) == 1);
    // A round of no whole second is no longer than none.
    TeamFile none = one_team();
    CHECK_FALSE(count_training(none, 0, 16, timed(EndState::ROUND_OVER, 0)).best);
}

TEST_CASE("missions open as they are won, as far as basic training reaches", "[lesson-results]") {
    Team team;
    CHECK(next_mission(team) == 0);
    CHECK_FALSE(mission_open(team, 0));

    team.training_medals.front() = 1;
    CHECK(mission_open(team, 0));
    CHECK_FALSE(mission_open(team, 1));
    CHECK_FALSE(mission_open(team, -1));

    for (std::size_t mission = 0; mission < 20; ++mission) {
        team.missions.at(mission).medal = Medal::BRONZE;
    }

    CHECK(next_mission(team) == 20);
    CHECK(mission_open(team, 11));
    CHECK_FALSE(mission_open(team, 12));
    team.training_medals.front() = 2;
    CHECK(mission_open(team, 20));
    CHECK_FALSE(mission_open(team, 21));

    team.training_medals.front() = 3;
    for (std::size_t mission = 0; mission < 32; ++mission) {
        team.missions.at(mission).medal = Medal::GOLD;
    }

    CHECK(next_mission(team) == 32);
    CHECK(mission_open(team, 32));
    CHECK_FALSE(mission_open(team, 33));
}

TEST_CASE("basic training opens a part at a time, and the events are always open", "[lesson-results]") {
    Team team;
    CHECK(lesson_open(team, 1));
    CHECK(lesson_open(team, 3));
    CHECK_FALSE(lesson_open(team, 4));
    CHECK(lesson_open(team, 11));
    CHECK(lesson_open(team, 16));

    team.training_medals.front() = 1;
    CHECK(lesson_open(team, 6));
    CHECK_FALSE(lesson_open(team, 7));
    team.training_medals.front() = 2;
    CHECK(lesson_open(team, 9));
    team.training_medals.front() = 3;
    CHECK(lesson_open(team, 9));
    team.training_medals.front() = -1;
    CHECK(lesson_open(team, 3));
    CHECK_FALSE(lesson_open(team, 4));
}
