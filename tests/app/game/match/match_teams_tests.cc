// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/assets/game_files/team.hh>
#include <wh/game/match/bot_rules.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/quick_options.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <vector>

using wh::assets::Team;
using wh::game::BotLevel;
using wh::game::BotPersonality;
using wh::game::BotRules;
using wh::game::ComputerPlayer;
using wh::game::MatchTeams;
using wh::game::read_saved_teams;
using wh::match_setup::StepWay;
using wh::testing::TempFolder;

namespace {

Team named(const std::string& name) {
    Team team;
    team.name = wh::assets::make_team_name(name);
    return team;
}

// The teams' colours, in the match's order.
std::vector<int> colours(const MatchTeams& teams) {
    std::vector<int> each;
    for (const auto& team : teams.teams()) {
        each.push_back(team.alliance);
    }

    return each;
}

void write_file(const std::filesystem::path& file, std::span<const std::uint8_t> bytes) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

}  // namespace

TEST_CASE("a team added goes in last, in the first free colour, with three worms and no handicap", "[match-teams]") {
    MatchTeams teams;
    CHECK(teams.add(named("1-UP"), 0));
    CHECK(teams.add(named("2-UP"), 3));
    CHECK(teams.add(named("3-UP"), 1));
    CHECK(colours(teams) == std::vector{0, 1, 2});
    CHECK(wh::assets::team_text(teams.teams()[1].team.name) == "2-UP");
    CHECK(teams.teams()[1].store_index == 3);
    CHECK(teams.teams()[1].worm_count == 3);
    CHECK(teams.teams()[1].handicap == 0);

    // The colour a team leaves is the next one taken.
    teams.remove(1);
    CHECK(teams.add(named("4-UP"), 2));
    CHECK(colours(teams) == std::vector{0, 2, 1});
}

TEST_CASE("a computer team is one WA's lobby takes as a computer player, and WA's computer plays it at its level",
          "[match-teams]") {
    Team computer = named("CPU 1");
    CHECK_FALSE(wh::game::computer_team(computer));
    const std::uint8_t level = GENERATE(std::uint8_t{1}, std::uint8_t{3}, wh::assets::MAX_CPU_LEVEL);
    CAPTURE(level);
    computer.cpu_level = level;
    CHECK(wh::game::computer_team(computer));

    MatchTeams teams;
    CHECK(teams.add(computer, 0));
    CHECK(teams.add(named("1-UP"), 1));
    CHECK(teams.saved_computer(0));
    CHECK_FALSE(teams.saved_computer(1));
    CHECK_FALSE(teams.saved_computer(2));
    // WA's computer plays it, whichever way the player steps it.
    CHECK(teams.played_by(0) == ComputerPlayer::WA);
    CHECK_FALSE(teams.played_by_bot(0));
    teams.step_player(0, StepWay::UP);
    teams.step_player(0, StepWay::DOWN);
    CHECK(teams.played_by(0) == ComputerPlayer::WA);
    CHECK(teams.played_by_computer(0));
    // Its level is its own, and doesn't step.
    CHECK(teams.cpu_level(0) == static_cast<std::int8_t>(level));
    teams.step_cpu_level(0, StepWay::UP);
    teams.step_cpu_level(0, StepWay::DOWN);
    CHECK(teams.cpu_level(0) == static_cast<std::int8_t>(level));
    const auto live = teams.live_teams();
    CHECK(live[0].team.cpu_level == level);
    CHECK(live[1].team.cpu_level == 0);
}

TEST_CASE("a team put in keeps its colour, worms and handicap, and ten fill the match", "[match-teams]") {
    MatchTeams teams;
    Team computer = named("Computer");
    computer.cpu_level = 4;
    REQUIRE(teams.put(
        {.team = computer, .store_index = -1, .alliance = 1, .worm_count = 6, .handicap = 0, .player = std::nullopt}));
    REQUIRE(teams.teams().size() == 1);
    CHECK(teams.teams()[0].alliance == 1);
    CHECK(teams.teams()[0].worm_count == 6);
    CHECK(teams.saved_computer(0));
    CHECK(teams.played_by_computer(0));
    CHECK(teams.cpu_level(0) == 4);

    for (int added = 1; added < 10; ++added) {
        CHECK(teams.put({.team = named("Player"),
                         .store_index = 0,
                         .alliance = 0,
                         .worm_count = 2,
                         .handicap = 0,
                         .player = std::nullopt}));
    }

    CHECK(teams.full());
    CHECK_FALSE(teams.put({.team = named("Eleventh"),
                           .store_index = 1,
                           .alliance = 0,
                           .worm_count = 2,
                           .handicap = 0,
                           .player = std::nullopt}));
}

TEST_CASE("a saved team goes in once, and ten teams fill the match", "[match-teams]") {
    MatchTeams teams;
    CHECK(teams.add(named("1-UP"), 0));
    CHECK(teams.has(0));
    CHECK_FALSE(teams.has(1));
    CHECK_FALSE(teams.add(named("1-UP"), 0));

    for (std::int8_t place = 1; place < 10; ++place) {
        CHECK_FALSE(teams.full());
        CHECK(teams.add(named(std::format("{}-UP", place + 1)), place));
    }

    CHECK(teams.full());
    CHECK_FALSE(teams.add(named("11-UP"), 10));
    CHECK(colours(teams) == std::vector{0, 1, 2, 3, 4, 5, 6, 7, 8, 9});
    CHECK(teams.teams().size() == wh::match_setup::LIVE_TEAM_SLOTS);

    // A team past the last is no team to take out.
    teams.remove(10);
    CHECK(teams.teams().size() == 10);
}

TEST_CASE("a match is past WA with a seventh team or a colour WA has not, and then steps round all ten colours",
          "[match-teams]") {
    MatchTeams teams;
    for (std::int8_t place = 0; place < 6; ++place) {
        REQUIRE(teams.add(named("Team"), place));
    }

    CHECK_FALSE(teams.past_wa());
    teams.step_colour(5, StepWay::UP, false);
    CHECK(teams.teams()[5].alliance == 0);
    REQUIRE(teams.add(named("Seventh"), 6));
    CHECK(teams.past_wa());
    teams.step_colour(4, StepWay::DOWN, false);
    teams.step_colour(5, StepWay::DOWN, false);
    CHECK(teams.teams()[5].alliance == 9);

    // The seventh gone, the colour alone keeps the match Bait & Tackle's, until
    // it is WA's again.
    teams.remove(6);
    CHECK(teams.past_wa());
    teams.step_colour(5, StepWay::UP, false);
    CHECK_FALSE(teams.past_wa());
    teams.step_colour(5, StepWay::DOWN, false);
    CHECK(teams.teams()[5].alliance == 5);

    // In a Bait & Tackle match the colours are there with fewer teams.
    teams.step_colour(5, StepWay::UP, true);
    CHECK(teams.teams()[5].alliance == 6);
}

TEST_CASE("a saved team saved again is the match's as it is now, in its colour, worms and handicap", "[match-teams]") {
    MatchTeams teams;
    REQUIRE(teams.add(named("1-UP"), 0));
    REQUIRE(teams.add(named("2-UP"), 4));
    teams.step_colour(1, StepWay::UP, false);
    teams.saved_again(4, named("Robots"));
    teams.saved_again(7, named("Nobody"));
    REQUIRE(teams.teams().size() == 2);
    CHECK(teams.teams()[1].team == named("Robots"));
    CHECK(teams.teams()[1].alliance == 2);
    CHECK(teams.teams()[0].team == named("1-UP"));
}

TEST_CASE("a team's colour and handicap go round, and its worms stop at 1 and 8", "[match-teams]") {
    MatchTeams teams;
    CHECK(teams.add(named("1-UP"), 0));
    const auto team = [&teams] { return teams.teams().front(); };

    teams.step_colour(0, StepWay::DOWN, false);
    CHECK(team().alliance == 5);
    teams.step_colour(0, StepWay::UP, false);
    teams.step_colour(0, StepWay::UP, false);
    CHECK(team().alliance == 1);

    teams.step_handicap(0, StepWay::UP);
    CHECK(team().handicap == 1);
    teams.step_handicap(0, StepWay::UP);
    CHECK(team().handicap == -1);
    teams.step_handicap(0, StepWay::DOWN);
    CHECK(team().handicap == 1);

    for (int step = 0; step < 10; ++step) {
        teams.step_worms(0, StepWay::UP);
    }

    CHECK(team().worm_count == 8);
    for (int step = 0; step < 10; ++step) {
        teams.step_worms(0, StepWay::DOWN);
    }

    CHECK(team().worm_count == 1);
    CHECK_THROWS(teams.step_worms(1, StepWay::UP));
}

TEST_CASE("the saved teams are User\\Teams\\WG.WGT's, in its order, and none without it", "[match-teams]") {
    const TempFolder folder("wh-match-teams");
    const auto none = read_saved_teams(folder.root());
    REQUIRE(none.has_value());
    CHECK(none->teams.empty());
    CHECK(none->can_save);
    CHECK_FALSE(none->found);

    wh::assets::TeamFile file;
    file.teams = {named("1-UP"), named("CPU 1")};
    const auto bytes = wh::assets::write_team_file(file);
    REQUIRE(bytes.has_value());
    // In any case, as the game's folder has it.
    write_file(folder.root() / "user" / "teams" / "wg.wgt", *bytes);
    const auto saved = read_saved_teams(folder.root());
    REQUIRE(saved.has_value());
    CHECK(saved->teams == file.teams);
    CHECK(saved->can_save);
}

TEST_CASE("a team file the game can't read says why", "[match-teams]") {
    const TempFolder folder("wh-match-teams");
    const std::filesystem::path file = folder.root() / "User" / "Teams" / "WG.WGT";
    const std::vector<std::uint8_t> short_header{'W', 'G', 'T'};
    write_file(file, short_header);
    CHECK(read_saved_teams(folder.root()).error() == "User\\Teams\\WG.WGT can't be read: its header is cut short");

    std::vector<std::uint8_t> other(wh::assets::TEAM_FILE_HEADER_SIZE, 0);
    other[0] = 'W';
    other[1] = 'G';
    other[2] = 'X';
    write_file(file, other);
    CHECK(read_saved_teams(folder.root()).error() == "User\\Teams\\WG.WGT can't be read: it isn't a team file");

    other[1] = 'Z';
    write_file(file, other);
    CHECK(read_saved_teams(folder.root()).error() ==
          "User\\Teams\\WG.WGT can't be read: an older version of the game wrote it");

    wh::assets::TeamFile one;
    one.teams = {named("1-UP")};
    auto bytes = wh::assets::write_team_file(one).value();
    bytes.resize(bytes.size() - 1);
    write_file(file, bytes);
    CHECK(read_saved_teams(folder.root()).error() == "User\\Teams\\WG.WGT can't be read: a team in it is cut short");
}

TEST_CASE("a team goes in played by the player, and steps round the bot and WA's computer, team by team",
          "[match-teams]") {
    MatchTeams teams;
    REQUIRE(teams.add(named("Red"), 0));
    REQUIRE(teams.add(named("Blue"), 1));
    CHECK_FALSE(teams.played_by(0).has_value());
    CHECK_FALSE(teams.played_by_bot(1));
    CHECK_FALSE(teams.played_by_bot(2));
    CHECK_FALSE(teams.played_by(2).has_value());
    CHECK_FALSE(teams.played_by_computer(2));

    // Up: the bot, WA's computer, the player again.
    teams.step_player(1, StepWay::UP);
    CHECK_FALSE(teams.played_by(0).has_value());
    CHECK(teams.played_by_bot(1));
    CHECK(teams.played_by_computer(1));
    teams.step_player(1, StepWay::UP);
    CHECK(teams.played_by(1) == ComputerPlayer::WA);
    CHECK_FALSE(teams.played_by_bot(1));
    teams.step_player(1, StepWay::UP);
    CHECK_FALSE(teams.played_by(1).has_value());
    CHECK_FALSE(teams.played_by_computer(1));

    // Down goes the other way round, and each team has its own.
    teams.step_player(1, StepWay::DOWN);
    CHECK(teams.played_by(1) == ComputerPlayer::WA);
    teams.step_player(0, StepWay::UP);
    CHECK(teams.played_by_bot(0));
    CHECK(teams.played_by(1) == ComputerPlayer::WA);
    teams.step_player(1, StepWay::DOWN);
    CHECK(teams.played_by_bot(1));
    teams.step_player(1, StepWay::DOWN);
    CHECK_FALSE(teams.played_by(1).has_value());
    teams.step_player(1, StepWay::DOWN);

    // Who plays it goes with its team as another is taken out.
    teams.remove(0);
    CHECK(teams.played_by(0) == ComputerPlayer::WA);
    CHECK_FALSE(teams.played_by(1).has_value());
}

TEST_CASE(
    "WA's computer plays a team given it at level 3, stepping from 1 to 5 without going round, and the match "
    "takes the team as a computer team",
    "[match-teams]") {
    MatchTeams teams;
    REQUIRE(teams.add(named("Red"), 0));
    REQUIRE(teams.add(named("Blue"), 1));
    // A team the player plays has no level to step.
    teams.step_cpu_level(0, StepWay::UP);
    CHECK(teams.cpu_level(0) == wh::game::FIRST_CPU_LEVEL);
    CHECK(teams.cpu_level(5) == wh::game::FIRST_CPU_LEVEL);

    teams.step_player(0, StepWay::DOWN);
    CHECK(teams.cpu_level(0) == 3);
    teams.step_cpu_level(0, StepWay::UP);
    teams.step_cpu_level(0, StepWay::UP);
    teams.step_cpu_level(0, StepWay::UP);
    CHECK(teams.cpu_level(0) == 5);
    for (int step = 0; step < 6; ++step) {
        teams.step_cpu_level(0, StepWay::DOWN);
    }

    CHECK(teams.cpu_level(0) == 1);
    teams.step_cpu_level(0, StepWay::UP);

    // WA's makes it a computer team at its level; the bot leaves it the
    // player's to the match, and the level stays for WA's again.
    const auto wa = teams.live_teams();
    CHECK(wa[0].team.cpu_level == 2);
    CHECK(wa[0].team.lobby_player() == -40);
    CHECK(wa[1].team.cpu_level == 0);
    teams.step_player(0, StepWay::DOWN);
    CHECK(teams.played_by_bot(0));
    CHECK(teams.live_teams()[0].team.cpu_level == 0);
    teams.step_player(0, StepWay::UP);
    CHECK(teams.cpu_level(0) == 2);
    // The saved team itself is as it was.
    CHECK(teams.teams()[0].team.cpu_level == 0);
}

TEST_CASE("the bot plays a team at Medium, and its level steps from Easy to Expert without going round",
          "[match-teams]") {
    MatchTeams teams;
    REQUIRE(teams.add(named("Red"), 0));
    // A team the player plays has no level to step.
    teams.step_bot_level(0, StepWay::UP);
    CHECK(teams.bot_level(0) == BotLevel::MEDIUM);
    CHECK(teams.bot_level(5) == BotLevel::MEDIUM);

    teams.step_player(0, StepWay::UP);
    CHECK(teams.bot_level(0) == BotLevel::MEDIUM);
    teams.step_bot_level(0, StepWay::UP);
    CHECK(teams.bot_level(0) == BotLevel::HARD);
    teams.step_bot_level(0, StepWay::UP);
    CHECK(teams.bot_level(0) == BotLevel::EXPERT);
    teams.step_bot_level(0, StepWay::UP);
    CHECK(teams.bot_level(0) == BotLevel::EXPERT);
    teams.step_bot_level(0, StepWay::DOWN);
    teams.step_bot_level(0, StepWay::DOWN);
    teams.step_bot_level(0, StepWay::DOWN);
    teams.step_bot_level(0, StepWay::DOWN);
    CHECK(teams.bot_level(0) == BotLevel::EASY);

    // Played by the player and by the bot again, it is at Medium.
    teams.step_player(0, StepWay::DOWN);
    teams.step_player(0, StepWay::UP);
    CHECK(teams.bot_level(0) == BotLevel::MEDIUM);
}

TEST_CASE("the bot plays a team Balanced, and its personality goes round either way", "[match-teams]") {
    MatchTeams teams;
    REQUIRE(teams.add(named("Red"), 0));
    // A team the player plays has none to step.
    teams.step_bot_personality(0, StepWay::UP);
    CHECK(teams.bot_personality(0) == BotPersonality::BALANCED);
    CHECK(teams.bot_personality(5) == BotPersonality::BALANCED);

    teams.step_player(0, StepWay::UP);
    CHECK(teams.bot_personality(0) == BotPersonality::BALANCED);
    teams.step_bot_personality(0, StepWay::UP);
    CHECK(teams.bot_personality(0) == BotPersonality::RECKLESS);
    teams.step_bot_personality(0, StepWay::DOWN);
    teams.step_bot_personality(0, StepWay::DOWN);
    CHECK(teams.bot_personality(0) == BotPersonality::KNOCK_OFF_ARTIST);
    teams.step_bot_personality(0, StepWay::UP);
    CHECK(teams.bot_personality(0) == BotPersonality::BALANCED);
}

TEST_CASE("the bot's teams keep to no scheme's rules until the player steps to some, which go round either way",
          "[match-teams]") {
    MatchTeams teams;
    CHECK(teams.bot_rules() == BotRules::NONE);
    for (const BotRules next : {BotRules::SHOPPER, BotRules::ROPER, BotRules::FORT, BotRules::BNG, BotRules::NONE}) {
        teams.step_bot_rules(StepWay::UP);
        CHECK(teams.bot_rules() == next);
    }

    teams.step_bot_rules(StepWay::DOWN);
    CHECK(teams.bot_rules() == BotRules::BNG);
}
