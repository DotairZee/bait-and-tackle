// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/missions/deathmatch.hh>

#include <resources/match_language.hh>

#include <wh/assets/text/language.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/sim/messages/player_command.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wh::game {

namespace {

using assets::LanguageString;
using assets::TeamUnlock;

// A line of the table, the player's team's worms and the computer teams'
// levels and worms; a computer team of no worms is none.
struct LineUpRow {
    std::int8_t team_worms = 0;
    std::array<DeathmatchOpponent, 5> opponents{};
};

constexpr DeathmatchOpponent NONE{.cpu_level = 1, .worms = 0};

// WA's line-ups by step.
constexpr std::array<LineUpRow, DEATHMATCH_STEPS> LINE_UPS{{
    {.team_worms = 8, .opponents = {{{1, 1}, {1, 1}, {1, 1}, NONE, NONE}}},
    {.team_worms = 8, .opponents = {{{1, 2}, {1, 1}, {1, 1}, NONE, NONE}}},
    {.team_worms = 8, .opponents = {{{1, 2}, {1, 2}, {1, 2}, NONE, NONE}}},
    {.team_worms = 8, .opponents = {{{1, 2}, {1, 2}, {1, 2}, {1, 2}, NONE}}},
    {.team_worms = 8, .opponents = {{{2, 2}, {1, 2}, {1, 2}, {1, 2}, {1, 2}}}},
    {.team_worms = 8, .opponents = {{{2, 4}, {1, 4}, {1, 2}, NONE, NONE}}},
    {.team_worms = 8, .opponents = {{{3, 6}, {1, 4}, NONE, NONE, NONE}}},
    {.team_worms = 6, .opponents = {{{3, 2}, {3, 2}, {2, 4}, NONE, NONE}}},
    {.team_worms = 6, .opponents = {{{5, 4}, {1, 6}, NONE, NONE, NONE}}},
    {.team_worms = 6, .opponents = {{{4, 2}, {4, 2}, {4, 2}, {3, 2}, {2, 2}}}},
    {.team_worms = 6, .opponents = {{{4, 6}, {2, 2}, {2, 2}, NONE, NONE}}},
    {.team_worms = 6, .opponents = {{{4, 4}, {3, 3}, {3, 2}, {3, 1}, NONE}}},
    {.team_worms = 6, .opponents = {{{4, 8}, {4, 1}, {1, 1}, NONE, NONE}}},
    {.team_worms = 4, .opponents = {{{5, 4}, {1, 4}, NONE, NONE, NONE}}},
    {.team_worms = 4, .opponents = {{{5, 2}, {4, 2}, {4, 2}, {4, 2}, {4, 2}}}},
    {.team_worms = 4, .opponents = {{{5, 4}, {4, 4}, NONE, NONE, NONE}}},
    {.team_worms = 4, .opponents = {{{5, 4}, {4, 4}, {3, 2}, NONE, NONE}}},
    {.team_worms = 4, .opponents = {{{5, 8}, {1, 2}, NONE, NONE, NONE}}},
    {.team_worms = 4, .opponents = {{{5, 6}, {4, 6}, NONE, NONE, NONE}}},
    {.team_worms = 2, .opponents = {{{5, 5}, {4, 4}, {3, 3}, {2, 2}, {1, 1}}}},
    {.team_worms = 2, .opponents = {{{5, 5}, {5, 4}, {5, 3}, {5, 2}, {5, 1}}}},
}};

// A win's ranks; the rank past which a win reaches the top.
constexpr std::int8_t RANKS_A_WIN = 2;
constexpr std::int8_t LAST_RANK_BELOW_TOP = TOP_DEATHMATCH_RANK - 1;

// WA's seed from the time: its remainder by this, times this, plus this.
constexpr std::uint32_t SEED_RANGE = 210516;
constexpr std::uint32_t SEED_STEP = 10201;
constexpr std::uint32_t SEED_OFFSET = 10200;

// Under a snapshot rule the match won counts only past these.
constexpr std::int32_t LEAST_SNAPSHOT_MATCH_MS = 15000;
constexpr std::int32_t LEAST_SNAPSHOT_TURN_MS = 5000;

// The player's team, then the computer teams, as the screen's lobby puts
// them: the player's in alliance 0, the computer's allied in alliance 1.
constexpr std::int8_t TEAM_ALLIANCE = 0;
constexpr std::int8_t COMPUTER_ALLIANCE = 1;
// The game's fanfare its computer teams have.
constexpr std::string_view COMPUTER_FANFARE = "scifisynth.wav";
// The computer teams' names, and their worms', by the team's place.
constexpr std::int32_t COMPUTER_WORM_NAMES = 8;

bool fault(sim::EndState state) {
    return state == sim::EndState::FAULT || state == sim::EndState::UNKNOWN_7 ||
           state == sim::EndState::PLAYBACK_SETTLED || state == sim::EndState::UNKNOWN_9;
}

// A computer team of the line-up, the `place`-th from 0.
match_setup::LiveTeam computer_team(const MatchLanguage& language, std::size_t place,
                                    const DeathmatchOpponent& opponent) {
    const auto number = static_cast<std::int32_t>(place);
    assets::Team team;
    team.name = assets::make_team_name(
        language.words(static_cast<LanguageString>(std::to_underlying(LanguageString::TEAM_COMP_1_NAME) + number)));
    for (std::size_t worm = 0; worm < team.worm_names.size(); ++worm) {
        const std::int32_t key = std::to_underlying(LanguageString::TEAM_COMP_1_WORM_1) +
                                 (number * COMPUTER_WORM_NAMES) + static_cast<std::int32_t>(worm);
        team.worm_names.at(worm) = assets::make_team_name(language.words(static_cast<LanguageString>(key)));
    }

    team.cpu_level = static_cast<std::uint8_t>(opponent.cpu_level);
    team.speech_bank = assets::make_team_path(assets::BASE_LANGUAGE);
    team.speech_bank_built_in = 1;
    team.fanfare = assets::make_team_path(COMPUTER_FANFARE);
    team.fanfare_built_in = 1;
    return {
        .team = team, .store_index = -1, .alliance = COMPUTER_ALLIANCE, .worm_count = opponent.worms, .handicap = 0};
}

}  // namespace

std::size_t deathmatch_step(std::int8_t rank) {
    return static_cast<std::size_t>(
        std::clamp<std::int32_t>(rank / RANKS_A_WIN, 0, static_cast<std::int32_t>(DEATHMATCH_STEPS) - 1));
}

DeathmatchLineUp deathmatch_line_up(std::int8_t rank) {
    const LineUpRow& row = LINE_UPS.at(deathmatch_step(rank));
    DeathmatchLineUp line_up{.team_worms = row.team_worms, .opponents = {}};
    for (const DeathmatchOpponent& opponent : row.opponents) {
        if (opponent.worms != 0) {
            line_up.opponents.push_back(opponent);
        }
    }

    return line_up;
}

LanguageString deathmatch_rank_name(std::int8_t rank) {
    return static_cast<LanguageString>(std::to_underlying(LanguageString::TEAMRANK_0) +
                                       static_cast<std::int32_t>(deathmatch_step(rank)));
}

std::vector<std::string> deathmatch_rank_names(const std::filesystem::path& game_folder) {
    const MatchLanguage language(filesystem::GameFolder(game_folder), assets::BASE_LANGUAGE,
                                 match_setup::LIVE_LOGIC_VERSION);
    std::vector<std::string> names;
    names.reserve(DEATHMATCH_STEPS);
    for (std::size_t step = 0; step < DEATHMATCH_STEPS; ++step) {
        names.push_back(language.words(static_cast<LanguageString>(std::to_underlying(LanguageString::TEAMRANK_0) +
                                                                   static_cast<std::int32_t>(step))));
    }

    return names;
}

std::uint32_t deathmatch_seed(std::uint32_t random) { return ((random % SEED_RANGE) * SEED_STEP) + SEED_OFFSET; }

DeathmatchOutcome deathmatch_outcome(const sim::RoundResults& results) {
    const sim::EndState state = results.end_state;
    if (state == sim::EndState::PLAYING || state == sim::EndState::QUIT) {
        return DeathmatchOutcome::QUIT;
    }

    // WA reads the times as signed.
    const bool long_enough =
        results.snapshot_rule == 0 || (static_cast<std::int32_t>(results.match_time_ms) >= LEAST_SNAPSHOT_MATCH_MS &&
                                       static_cast<std::int32_t>(results.turn_time_ms) >= LEAST_SNAPSHOT_TURN_MS);
    const bool won = results.top_team == 1 && state != sim::EndState::DRAW && !fault(state) && long_enough;
    return won ? DeathmatchOutcome::WON : DeathmatchOutcome::LOST;
}

DeathmatchCounted count_deathmatch(assets::TeamFile& file, std::size_t place, DeathmatchOutcome outcome) {
    DeathmatchCounted counted{.outcome = outcome, .rank_before = 0, .rank = 0, .unlocked = std::nullopt};
    if (place >= file.teams.size()) {
        return counted;
    }

    std::int8_t& rank = file.teams[place].deathmatch_rank;
    counted.rank_before = rank;
    if (outcome == DeathmatchOutcome::WON) {
        const std::int32_t raised = rank + RANKS_A_WIN;
        if (raised > LAST_RANK_BELOW_TOP) {
            rank = TOP_DEATHMATCH_RANK;
            if (!file.unlocks.has(TeamUnlock::GOD_WORMS)) {
                file.unlocks.set(TeamUnlock::GOD_WORMS, true);
                counted.unlocked = TeamUnlock::GOD_WORMS;
            }
        } else {
            rank = static_cast<std::int8_t>(raised);
        }
    } else {
        rank = static_cast<std::int8_t>(std::max(rank - 1, 0));
    }

    counted.rank = rank;
    return counted;
}

std::expected<LocalChoices, std::string> deathmatch_choices(const std::filesystem::path& game_folder,
                                                            const assets::BuiltinSchemes& builtins,
                                                            const assets::Team& team, std::int8_t store_index,
                                                            std::uint32_t random) {
    if (computer_team(team)) {
        return std::unexpected("a computer team doesn't play a deathmatch");
    }

    // Intermediate, with one win needed.
    const MatchScheme intermediate(builtins);
    std::array<std::uint8_t, MATCH_SCHEME_SIZE> bytes{};
    std::ranges::copy(intermediate.bytes(), bytes.begin());
    bytes.at(static_cast<std::size_t>(std::to_underlying(assets::SchemeOption::NUMBER_OF_WINS))) = 1;

    const DeathmatchLineUp line_up = deathmatch_line_up(team.deathmatch_rank);
    MatchTeams teams;
    teams.put({.team = team,
               .store_index = store_index,
               .alliance = TEAM_ALLIANCE,
               .worm_count = line_up.team_worms,
               .handicap = 0});
    const MatchLanguage language(filesystem::GameFolder(game_folder), assets::BASE_LANGUAGE,
                                 match_setup::LIVE_LOGIC_VERSION);
    for (std::size_t place = 0; place < line_up.opponents.size(); ++place) {
        teams.put(computer_team(language, place, line_up.opponents[place]));
    }

    const std::uint32_t seed = deathmatch_seed(random);
    return LocalChoices{.scheme = MatchScheme(intermediate.builtin(), false, bytes),
                        .teams = std::move(teams),
                        .computer = ComputerPlayer::WA,
                        .map = seeded_map(seed),
                        .rolling_seed = seed,
                        .screen = LocalScreen::DEATHMATCH};
}

}  // namespace wh::game
