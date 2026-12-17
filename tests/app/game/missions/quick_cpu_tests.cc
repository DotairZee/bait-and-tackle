// SPDX-License-Identifier: GPL-3.0-or-later
// WA.exe's Quick CPU: the language's own team against one computer team, and
// the flags the lobby gives the teams a Single player screen adds.
#include <wh/assets/game_files/team.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/assets/text/language.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/missions/deathmatch.hh>
#include <wh/game/missions/quick_cpu.hh>
#include <wh/match_setup/live_request.hh>

#include <support/builtin_schemes_program.hh>
#include <support/paletted_bmp.hh>
#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

using wh::assets::Team;
using wh::filesystem::GameFolder;
using wh::game::quick_cpu_choices;
using wh::testing::TempFolder;

namespace {

constexpr std::string_view ENGLISH = "DATA\\User\\Languages\\3.8.1\\English.txt";
constexpr std::string_view LANGUAGE_TEXT =
    "\xEF\xBB\xBF"
    "English\n"
    "TEAM_HUMAN \"Human Team\"\n"
    "TEAM_HUMAN_WORM_1 \"Alpha\"\n"
    "TEAM_HUMAN_WORM_4 \"Delta\"\n"
    "TEAM_COMP_1_NAME \"Team One\"\n"
    "TEAM_COMP_1_WORM_1 \"First Worm\"\n"
    "TEAM_COMP_1_WORM_5 \"Fifth Worm\"\n";

constexpr std::int32_t FLAG_WIDTH = 20;
constexpr std::int32_t FLAG_HEIGHT = 17;
constexpr std::uint8_t FILL = 3;
// The top left pixel of each flag: the country's, then each computer level's.
constexpr std::uint8_t COUNTRY_CORNER = 7;
constexpr std::uint8_t LEVEL_3_CORNER = 9;
constexpr std::uint8_t LEVEL_5_CORNER = 11;

void write_language(const GameFolder& folder) {
    std::vector<std::uint8_t> bytes;
    for (const char character : LANGUAGE_TEXT) {
        bytes.push_back(static_cast<std::uint8_t>(character));
    }

    REQUIRE(folder.write(ENGLISH, bytes));
}

// The flags the game's Default folder has, named in the cases the game's
// files have them.
void write_flags(const GameFolder& folder) {
    std::array<wh::assets::Rgb, wh::assets::test::PALETTED_BMP_COLOURS> table{};
    // Each colour its own, as the game's reader folds an index into the first
    // of its colour.
    table.at(FILL) = {.red = 1, .green = 33, .blue = 105};
    table.at(COUNTRY_CORNER) = {.red = 200, .green = 16, .blue = 46};
    table.at(LEVEL_3_CORNER) = {.red = 10, .green = 200, .blue = 10};
    table.at(LEVEL_5_CORNER) = {.red = 250, .green = 250, .blue = 0};
    const auto flag = [&table](std::uint8_t corner) {
        return wh::assets::test::paletted_bmp(FLAG_WIDTH, FLAG_HEIGHT, table, FILL, corner);
    };
    REQUIRE(folder.write("User\\Flags\\Default\\United Kingdom.bmp", flag(COUNTRY_CORNER)));
    REQUIRE(folder.write("User\\Flags\\Default\\cpuflag3.Bww", flag(LEVEL_3_CORNER)));
    REQUIRE(folder.write("User\\Flags\\Default\\cpuflag5.Bww", flag(LEVEL_5_CORNER)));
}

}  // namespace

TEST_CASE("a quick CPU match is the language's team against one computer team, on Intermediate as it is", "[game]") {
    const TempFolder temp("wh-app-game-quick-cpu");
    const GameFolder folder(temp.root());
    write_language(folder);
    write_flags(folder);

    const wh::game::LocalChoices choices =
        quick_cpu_choices(temp.root(), wh::assets::test::made_builtin_schemes(), std::uint32_t{1});
    CHECK(choices.screen == wh::game::LocalScreen::QUICK_CPU);
    CHECK(choices.scheme.builtin() == 2);
    CHECK(choices.scheme == wh::game::MatchScheme(wh::assets::test::made_builtin_schemes()));
    CHECK(choices.rolling_seed == wh::game::deathmatch_seed(1));
    CHECK(choices.map == wh::game::seeded_map(wh::game::deathmatch_seed(1)));

    const auto teams = choices.teams.teams();
    REQUIRE(teams.size() == 2);
    // The player plays their team, and WA's computer the other.
    CHECK_FALSE(choices.teams.played_by(0).has_value());
    CHECK(choices.teams.played_by(1) == wh::game::ComputerPlayer::WA);
    const Team& player = teams[0].team;
    CHECK(teams[0].store_index == -1);
    CHECK(teams[0].alliance == 0);
    CHECK(teams[0].worm_count == wh::game::QUICK_CPU_WORMS);
    CHECK(teams[0].player == std::int8_t{0});
    CHECK(wh::assets::team_text(player.name) == "Human Team");
    CHECK(wh::assets::team_text(player.worm_names[0]) == "Alpha");
    CHECK(wh::assets::team_text(player.worm_names[3]) == "Delta");
    CHECK(wh::assets::team_text(player.worm_names[4]).empty());
    CHECK(wh::assets::team_text(player.speech_bank) == wh::assets::BASE_LANGUAGE);
    CHECK(player.speech_bank_built_in == 1);
    CHECK(wh::assets::team_text(player.fanfare).empty());
    CHECK(player.fanfare_built_in == 0);
    CHECK(player.grave == 1);
    CHECK(player.flag.pixels.front() == COUNTRY_CORNER);
    CHECK(player.flag.pixels.back() == FILL);

    const Team& computer = teams[1].team;
    CHECK(teams[1].store_index == -1);
    CHECK(teams[1].alliance == 1);
    CHECK(teams[1].worm_count == wh::game::QUICK_CPU_WORMS);
    CHECK(computer.cpu_level == 5);
    CHECK(wh::assets::team_text(computer.name) == "Team One");
    CHECK(wh::assets::team_text(computer.worm_names[0]) == "First Worm");
    // A computer team names only the worms it has.
    CHECK(wh::assets::team_text(computer.worm_names[4]).empty());
    CHECK(wh::assets::team_text(computer.fanfare) == "scifisynth.wav");
    CHECK(computer.fanfare_built_in == 1);
    CHECK(computer.grave == 2);
    CHECK(computer.flag.pixels.front() == LEVEL_5_CORNER);

    // The lobby holds the computer team at -99, which no level gives.
    const auto live = choices.teams.live_teams();
    REQUIRE(live.size() == 2);
    CHECK(wh::match_setup::live_team(live[0]).player == 0);
    CHECK(wh::match_setup::live_team(live[1]).player == wh::game::QUICK_CPU_PLAYER);
}

TEST_CASE("a quick CPU match's teams keep blank flags when the game has none", "[game]") {
    const TempFolder temp("wh-app-game-quick-cpu-flagless");
    write_language(GameFolder(temp.root()));

    const wh::game::LocalChoices choices =
        quick_cpu_choices(temp.root(), wh::assets::test::made_builtin_schemes(), std::uint32_t{0});
    const auto teams = choices.teams.teams();
    REQUIRE(teams.size() == 2);
    CHECK(teams[0].team.flag == wh::assets::FlagPicture{});
    CHECK(teams[1].team.flag == wh::assets::FlagPicture{});
}

TEST_CASE("a deathmatch's computer teams have their levels' flags", "[game]") {
    const TempFolder temp("wh-app-game-deathmatch-flags");
    const GameFolder folder(temp.root());
    write_language(folder);
    write_flags(folder);

    // Step 6: level 3 with 6 worms and level 1 with 4, whose flag isn't there.
    Team player;
    player.deathmatch_rank = 13;
    const auto choices =
        wh::game::deathmatch_choices(temp.root(), wh::assets::test::made_builtin_schemes(), player, 0, 0U);
    REQUIRE(choices);
    const auto teams = choices->teams.teams();
    REQUIRE(teams.size() == 3);
    CHECK(teams[1].team.flag.pixels.front() == LEVEL_3_CORNER);
    CHECK(teams[2].team.flag == wh::assets::FlagPicture{});
    CHECK(wh::match_setup::live_team(teams[1]).player == -60);
}
