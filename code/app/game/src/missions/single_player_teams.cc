// SPDX-License-Identifier: GPL-3.0-or-later
#include <missions/single_player_teams.hh>

#include <resources/match_language.hh>

#include <wh/assets/sound/sound_tables.hh>
#include <wh/assets/text/language.hh>
#include <wh/game/teams/team_flags.hh>
#include <wh/match_setup/team_speech.hh>

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace wh::game {

namespace {

using assets::LanguageString;

// The computer teams are allied, in alliance 1.
constexpr std::int8_t COMPUTER_ALLIANCE = 1;
// The game's fanfare its computer teams have.
constexpr std::string_view COMPUTER_FANFARE = "scifisynth.wav";
// The language's names for the computer team in each place: its worms'
// names, eight a place, follow the five places' team names.
constexpr std::int32_t COMPUTER_WORM_NAMES = 8;
// A computer level from a player byte: (-player + LEVEL_ROUNDING) / PLAYER_PER_LEVEL.
constexpr std::int32_t PLAYER_PER_LEVEL = 20;
constexpr std::int32_t LEVEL_ROUNDING = PLAYER_PER_LEVEL - 1;
constexpr std::int32_t LOWEST_LEVEL = 1;
constexpr std::int32_t HIGHEST_LEVEL = 5;

std::int32_t level_of(std::int8_t player) { return (-player + LEVEL_ROUNDING) / PLAYER_PER_LEVEL; }

}  // namespace

assets::FlagPicture lobby_flag(const filesystem::GameFolder& folder, std::int8_t player) {
    const std::int32_t level = level_of(player);
    const std::string file = level >= LOWEST_LEVEL && level <= HIGHEST_LEVEL
                                 ? std::format("User\\Flags\\Default\\cpuflag{}.bww", level)
                                 : std::format("User\\Flags\\Default\\{}.bmp", DEFAULT_FLAG);
    if (const auto bytes = folder.read(file)) {
        if (const auto read = assets::read_flag_picture(*bytes)) {
            return read->picture;
        }
    }

    return {};
}

match_setup::LiveTeam computer_team(const MatchLanguage& language, const filesystem::GameFolder& folder,
                                    std::size_t place, std::int8_t player, std::int8_t worms) {
    const auto number = static_cast<std::int32_t>(place);
    assets::Team team;
    team.name = assets::make_team_name(
        language.words(static_cast<LanguageString>(std::to_underlying(LanguageString::TEAM_COMP_1_NAME) + number)));
    for (std::size_t worm = 0; worm < team.worm_names.size() && std::cmp_less(worm, worms); ++worm) {
        const std::int32_t key = std::to_underlying(LanguageString::TEAM_COMP_1_WORM_1) +
                                 (number * COMPUTER_WORM_NAMES) + static_cast<std::int32_t>(worm);
        team.worm_names.at(worm) = assets::make_team_name(language.words(static_cast<LanguageString>(key)));
    }

    team.cpu_level = static_cast<std::uint8_t>(level_of(player));
    team.speech_bank = assets::make_team_path(assets::default_speech_bank(match_setup::PLAYER_COUNTRY));
    team.speech_bank_built_in = 1;
    team.fanfare = assets::make_team_path(COMPUTER_FANFARE);
    team.fanfare_built_in = 1;
    team.flag = lobby_flag(folder, player);
    return {.team = team,
            .store_index = -1,
            .alliance = COMPUTER_ALLIANCE,
            .worm_count = worms,
            .handicap = 0,
            .player = player};
}

}  // namespace wh::game
