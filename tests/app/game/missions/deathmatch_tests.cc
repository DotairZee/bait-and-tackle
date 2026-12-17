// SPDX-License-Identifier: GPL-3.0-or-later
// WA.exe's Deathmatch: the match a team's rank calls for, how the screen
// judges the match, and the rank it counts into the team after it.
#include <wh/assets/game_files/scheme.hh>
#include <wh/assets/game_files/team.hh>
#include <wh/assets/text/language.hh>
#include <wh/assets/text/language_ids.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/missions/deathmatch.hh>
#include <wh/sim/match/round_results.hh>
#include <wh/sim/messages/player_command.hh>

#include <support/builtin_schemes_program.hh>
#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

using wh::assets::LanguageString;
using wh::assets::Team;
using wh::assets::TeamFile;
using wh::assets::TeamUnlock;
using wh::game::count_deathmatch;
using wh::game::deathmatch_choices;
using wh::game::deathmatch_line_up;
using wh::game::deathmatch_outcome;
using wh::game::deathmatch_rank_name;
using wh::game::deathmatch_rank_names;
using wh::game::deathmatch_seed;
using wh::game::deathmatch_step;
using wh::game::DeathmatchOutcome;
using wh::game::TOP_DEATHMATCH_RANK;
using wh::sim::EndState;
using wh::sim::RoundResults;

namespace {

constexpr std::string_view ENGLISH = "DATA\\User\\Languages\\3.8.1\\English.txt";
constexpr std::string_view LANGUAGE_TEXT =
    "\xEF\xBB\xBF"
    "English\n"
    "TEAMRANK_0 \"Fodder\"\n"
    "TEAMRANK_20 \"Legend\"\n"
    "TEAM_COMP_1_NAME \"Team One\"\n"
    "TEAM_COMP_1_WORM_1 \"First Worm\"\n"
    "TEAM_COMP_2_NAME \"Team Two\"\n"
    "TEAM_COMP_2_WORM_2 \"Second Worm\"\n";

// A round that ended `state` with `top_team` first in the standings.
RoundResults ended(EndState state, std::int32_t top_team) {
    RoundResults results;
    results.end_state = state;
    results.top_team = top_team;
    return results;
}

TeamFile file_of(std::int8_t rank) {
    TeamFile file;
    Team team;
    team.deathmatch_rank = rank;
    file.teams = {Team{}, team};
    return file;
}

void write_language(const wh::filesystem::GameFolder& folder) {
    std::vector<std::uint8_t> bytes;
    for (const char character : LANGUAGE_TEXT) {
        bytes.push_back(static_cast<std::uint8_t>(character));
    }

    REQUIRE(folder.write(ENGLISH, bytes));
}

}  // namespace

TEST_CASE("a team's rank picks its deathmatch: a step every two ranks, up to the last", "[game]") {
    CHECK(deathmatch_step(0) == 0);
    CHECK(deathmatch_step(1) == 0);
    CHECK(deathmatch_step(2) == 1);
    CHECK(deathmatch_step(39) == 19);
    CHECK(deathmatch_step(40) == 20);
    CHECK(deathmatch_step(127) == 20);
    // A rank below zero, which no file should hold, is the first step's.
    CHECK(deathmatch_step(-3) == 0);

    CHECK(deathmatch_rank_name(0) == LanguageString::TEAMRANK_0);
    CHECK(deathmatch_rank_name(TOP_DEATHMATCH_RANK) == LanguageString::TEAMRANK_20);
}

TEST_CASE("a deathmatch's line-up is the table's, without its empty places", "[game]") {
    const auto first = deathmatch_line_up(0);
    CHECK(first.team_worms == 8);
    REQUIRE(first.opponents.size() == 3);
    CHECK(first.opponents[0].cpu_level == 1);
    CHECK(first.opponents[0].worms == 1);

    const auto middle = deathmatch_line_up(16);
    CHECK(middle.team_worms == 6);
    REQUIRE(middle.opponents.size() == 2);
    CHECK(middle.opponents[0].cpu_level == 5);
    CHECK(middle.opponents[0].worms == 4);
    CHECK(middle.opponents[1].cpu_level == 1);
    CHECK(middle.opponents[1].worms == 6);

    const auto last = deathmatch_line_up(TOP_DEATHMATCH_RANK);
    CHECK(last.team_worms == 2);
    REQUIRE(last.opponents.size() == 5);
    for (std::size_t place = 0; place < last.opponents.size(); ++place) {
        CHECK(last.opponents[place].cpu_level == 5);
        CHECK(last.opponents[place].worms == static_cast<std::int8_t>(5 - place));
    }
}

TEST_CASE("a deathmatch's seed comes from the time's remainder, stepped and offset", "[game]") {
    CHECK(deathmatch_seed(0) == 10200U);
    CHECK(deathmatch_seed(1) == 20401U);
    CHECK(deathmatch_seed(210516) == 10200U);
    // The product wraps as WA's dword does.
    CHECK(deathmatch_seed(210515) == (210515U * 10201U) + 10200U);
}

TEST_CASE("a deathmatch is won by leading the standings at a round's end, and quit before it", "[game]") {
    CHECK(deathmatch_outcome(ended(EndState::PLAYING, 1)) == DeathmatchOutcome::QUIT);
    CHECK(deathmatch_outcome(ended(EndState::QUIT, 1)) == DeathmatchOutcome::QUIT);
    CHECK(deathmatch_outcome(ended(EndState::ROUND_OVER, 1)) == DeathmatchOutcome::WON);
    CHECK(deathmatch_outcome(ended(EndState::GAME_OVER, 1)) == DeathmatchOutcome::WON);
    CHECK(deathmatch_outcome(ended(EndState::ENDED_BY_SCRIPT, 1)) == DeathmatchOutcome::WON);
    CHECK(deathmatch_outcome(ended(EndState::ROUND_OVER, 2)) == DeathmatchOutcome::LOST);
    CHECK(deathmatch_outcome(ended(EndState::DRAW, 1)) == DeathmatchOutcome::LOST);
    CHECK(deathmatch_outcome(ended(EndState::FAULT, 1)) == DeathmatchOutcome::LOST);
    CHECK(deathmatch_outcome(ended(EndState::UNKNOWN_7, 1)) == DeathmatchOutcome::LOST);
    CHECK(deathmatch_outcome(ended(EndState::PLAYBACK_SETTLED, 1)) == DeathmatchOutcome::LOST);
    CHECK(deathmatch_outcome(ended(EndState::UNKNOWN_9, 1)) == DeathmatchOutcome::LOST);

    // Under a snapshot rule the match must last 15 seconds and its last turn 5.
    RoundResults snapshot = ended(EndState::ROUND_OVER, 1);
    snapshot.snapshot_rule = 1;
    snapshot.match_time_ms = 15000;
    snapshot.turn_time_ms = 5000;
    CHECK(deathmatch_outcome(snapshot) == DeathmatchOutcome::WON);
    snapshot.turn_time_ms = 4999;
    CHECK(deathmatch_outcome(snapshot) == DeathmatchOutcome::LOST);
    snapshot.turn_time_ms = 5000;
    snapshot.match_time_ms = 14999;
    CHECK(deathmatch_outcome(snapshot) == DeathmatchOutcome::LOST);
}

TEST_CASE("a won deathmatch raises the rank by two, and the top rank opens the God Worms option", "[game]") {
    TeamFile file = file_of(10);
    auto counted = count_deathmatch(file, 1, DeathmatchOutcome::WON);
    CHECK(counted.rank_before == 10);
    CHECK(counted.rank == 12);
    CHECK(file.teams[1].deathmatch_rank == 12);
    CHECK_FALSE(counted.unlocked);

    // From 38 a win reaches 40, which no win passes.
    file = file_of(38);
    counted = count_deathmatch(file, 1, DeathmatchOutcome::WON);
    CHECK(counted.rank == TOP_DEATHMATCH_RANK);
    CHECK(counted.unlocked == std::optional<TeamUnlock>(TeamUnlock::GOD_WORMS));
    CHECK(file.unlocks.has(TeamUnlock::GOD_WORMS));

    counted = count_deathmatch(file, 1, DeathmatchOutcome::WON);
    CHECK(counted.rank == TOP_DEATHMATCH_RANK);
    CHECK_FALSE(counted.unlocked);

    file = file_of(37);
    counted = count_deathmatch(file, 1, DeathmatchOutcome::WON);
    CHECK(counted.rank == 39);
    CHECK_FALSE(counted.unlocked);
}

TEST_CASE("a lost or quit deathmatch lowers the rank by one, down to zero", "[game]") {
    TeamFile file = file_of(5);
    CHECK(count_deathmatch(file, 1, DeathmatchOutcome::LOST).rank == 4);
    CHECK(count_deathmatch(file, 1, DeathmatchOutcome::QUIT).rank == 3);

    file = file_of(0);
    const auto counted = count_deathmatch(file, 1, DeathmatchOutcome::LOST);
    CHECK(counted.rank_before == 0);
    CHECK(counted.rank == 0);

    // A place past the file's teams changes nothing.
    file = file_of(5);
    const auto past = count_deathmatch(file, 2, DeathmatchOutcome::WON);
    CHECK(past.rank == 0);
    CHECK(file.teams[1].deathmatch_rank == 5);
}

TEST_CASE("the ranks' names are the game's words, each its key without them", "[game]") {
    const wh::testing::TempFolder temp("wh-app-game-deathmatch-ranks");
    const wh::filesystem::GameFolder folder(temp.root());
    write_language(folder);

    const auto names = deathmatch_rank_names(temp.root());
    REQUIRE(names.size() == wh::game::DEATHMATCH_STEPS);
    CHECK(names.front() == "Fodder");
    CHECK(names.back() == "Legend");
}

TEST_CASE("a deathmatch is the team against the line-up's computer teams, on Intermediate with one win", "[game]") {
    const wh::testing::TempFolder temp("wh-app-game-deathmatch-choices");
    const wh::filesystem::GameFolder folder(temp.root());
    write_language(folder);

    Team player;
    player.deathmatch_rank = 13;
    const auto choices =
        deathmatch_choices(temp.root(), wh::assets::test::made_builtin_schemes(), player, 4, std::uint32_t{1});
    REQUIRE(choices);
    CHECK(choices->screen == wh::game::LocalScreen::DEATHMATCH);
    CHECK(choices->scheme.builtin() == 2);
    CHECK(choices->scheme.bytes()[static_cast<std::size_t>(wh::assets::SchemeOption::NUMBER_OF_WINS)] == 1);
    CHECK(choices->rolling_seed == 20401U);
    CHECK(choices->map == wh::game::seeded_map(20401U));

    // Step 6: the team's 8 worms against level 3 with 6 and level 1 with 4.
    const auto teams = choices->teams.teams();
    REQUIRE(teams.size() == 3);
    CHECK(teams[0].store_index == 4);
    CHECK(teams[0].alliance == 0);
    CHECK(teams[0].worm_count == 8);
    CHECK(teams[0].team.cpu_level == 0);

    CHECK(teams[1].store_index == -1);
    CHECK(teams[1].alliance == 1);
    CHECK(teams[1].worm_count == 6);
    CHECK(teams[1].team.cpu_level == 3);
    CHECK(wh::assets::team_text(teams[1].team.name) == "Team One");
    CHECK(wh::assets::team_text(teams[1].team.worm_names[0]) == "First Worm");
    CHECK(wh::assets::team_text(teams[1].team.fanfare) == "scifisynth.wav");
    CHECK(teams[1].team.fanfare_built_in == 1);
    CHECK(wh::assets::team_text(teams[1].team.speech_bank) == wh::assets::BASE_LANGUAGE);
    CHECK(teams[1].team.speech_bank_built_in == 1);

    CHECK(teams[2].alliance == 1);
    CHECK(teams[2].worm_count == 4);
    CHECK(teams[2].team.cpu_level == 1);
    CHECK(wh::assets::team_text(teams[2].team.name) == "Team Two");
    CHECK(wh::assets::team_text(teams[2].team.worm_names[1]) == "Second Worm");

    // WA's computer plays the computer teams at their levels.
    const auto live = choices->teams.live_teams(choices->computer);
    REQUIRE(live.size() == 3);
    CHECK(live[0].team.lobby_player() == 0);
    CHECK(live[1].team.lobby_player() == -60);
    CHECK(live[2].team.lobby_player() == -20);
}

TEST_CASE("a computer team plays no deathmatch", "[game]") {
    Team computer;
    computer.cpu_level = 2;
    const auto choices = deathmatch_choices(std::filesystem::path("nowhere"), wh::assets::test::made_builtin_schemes(),
                                            computer, 0, std::uint32_t{0});
    CHECK_FALSE(choices);
}
