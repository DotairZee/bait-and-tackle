// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/missions/quick_cpu.hh>

#include <missions/single_player_teams.hh>
#include <resources/match_language.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/assets/sound/sound_tables.hh>
#include <wh/assets/text/language.hh>
#include <wh/assets/text/language_ids.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/missions/deathmatch.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/team_speech.hh>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <utility>

namespace wh::game {

namespace {

using assets::LanguageString;

constexpr std::int8_t PLAYER_ALLIANCE = 0;
// The gravestone byte of the player's team and of the computer team: grave2.spr
// and grave3.spr.
constexpr std::int8_t PLAYER_GRAVE = 1;
constexpr std::int8_t COMPUTER_GRAVE = 2;
// The human player's byte.
constexpr std::int8_t HUMAN_PLAYER = 0;

// The language's own team for the player, as WA's Quick CPU makes it, with
// the voice of the player's country.
match_setup::LiveTeam player_team(const MatchLanguage& language, const filesystem::GameFolder& folder) {
    assets::Team team;
    team.name = assets::make_team_name(language.words(LanguageString::TEAM_HUMAN));
    for (std::size_t worm = 0; std::cmp_less(worm, QUICK_CPU_WORMS); ++worm) {
        team.worm_names.at(worm) = assets::make_team_name(language.words(static_cast<LanguageString>(
            std::to_underlying(LanguageString::TEAM_HUMAN_WORM_1) + static_cast<std::int32_t>(worm))));
    }

    team.speech_bank = assets::make_team_path(assets::default_speech_bank(match_setup::PLAYER_COUNTRY));
    team.speech_bank_built_in = 1;
    team.grave = PLAYER_GRAVE;
    team.flag = lobby_flag(folder, HUMAN_PLAYER);
    return {.team = team,
            .store_index = -1,
            .alliance = PLAYER_ALLIANCE,
            .worm_count = QUICK_CPU_WORMS,
            .handicap = 0,
            .player = HUMAN_PLAYER};
}

}  // namespace

LocalChoices quick_cpu_choices(const std::filesystem::path& game_folder, const assets::BuiltinSchemes& builtins,
                               std::uint32_t random) {
    const filesystem::GameFolder folder(game_folder);
    const MatchLanguage language(folder, assets::BASE_LANGUAGE, match_setup::LIVE_LOGIC_VERSION);
    MatchTeams teams;
    teams.put(player_team(language, folder));
    match_setup::LiveTeam computer = computer_team(language, folder, 0, QUICK_CPU_PLAYER, QUICK_CPU_WORMS);
    computer.team.grave = COMPUTER_GRAVE;
    teams.put(computer);

    const std::uint32_t seed = deathmatch_seed(random);
    return LocalChoices{.scheme = MatchScheme(builtins),
                        .teams = std::move(teams),
                        .computer = ComputerPlayer::WA,
                        .map = seeded_map(seed),
                        .rolling_seed = seed,
                        .screen = LocalScreen::QUICK_CPU};
}

}  // namespace wh::game
