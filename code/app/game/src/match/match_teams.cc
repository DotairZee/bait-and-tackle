// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/match/match_teams.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/game/teams/team_store.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/quick_options.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

namespace wh::game {

namespace {

// `value` a step `way` within `least` to `most`, going round or stopping.
std::int8_t stepped(std::int8_t value, match_setup::StepWay way, std::int8_t least, std::int8_t most, bool wrap) {
    const int step = way == match_setup::StepWay::UP ? 1 : -1;
    const int next = value + step;
    if (next > most) {
        return wrap ? least : most;
    }

    if (next < least) {
        return wrap ? most : least;
    }

    return static_cast<std::int8_t>(next);
}

}  // namespace

bool MatchTeams::has(std::int8_t store_index) const {
    return std::ranges::contains(teams_, store_index, &match_setup::LiveTeam::store_index);
}

bool MatchTeams::past_wa() const {
    return ids::wide_match(teams_.size()) || std::ranges::any_of(teams_, [](const match_setup::LiveTeam& team) {
               return ids::added_colour(team.alliance);
           });
}

bool computer_team(const assets::Team& team) { return team.lobby_player() < 0; }

bool MatchTeams::add(const assets::Team& team, std::int8_t store_index) {
    if (full() || has(store_index)) {
        return false;
    }

    // More colours than teams in.
    std::array<bool, TEAM_COLOURS> used{};
    for (const match_setup::LiveTeam& in : teams_) {
        used.at(static_cast<std::size_t>(in.alliance)) = true;
    }

    const auto free = std::ranges::find(used, false);
    teams_.push_back({.team = team,
                      .store_index = store_index,
                      .alliance = static_cast<std::int8_t>(std::distance(used.begin(), free)),
                      .worm_count = match_setup::LOBBY_WORM_COUNT,
                      .handicap = 0,
                      .player = std::nullopt});
    computers_.emplace_back();
    return true;
}

bool MatchTeams::put(const match_setup::LiveTeam& team) {
    if (full()) {
        return false;
    }

    teams_.push_back(team);
    computers_.emplace_back();
    return true;
}

void MatchTeams::remove(std::size_t team) {
    if (team < teams_.size()) {
        teams_.erase(teams_.begin() + static_cast<std::ptrdiff_t>(team));
        computers_.erase(computers_.begin() + static_cast<std::ptrdiff_t>(team));
    }
}

bool MatchTeams::saved_computer(std::size_t team) const {
    return team < teams_.size() && computer_team(teams_[team].team);
}

bool MatchTeams::played_by_computer(std::size_t team) const {
    return saved_computer(team) || (team < computers_.size() && computers_[team].has_value());
}

std::optional<ComputerPlayer> MatchTeams::played_by(std::size_t team) const {
    if (saved_computer(team)) {
        return ComputerPlayer::WA;
    }

    if (team >= computers_.size()) {
        return std::nullopt;
    }

    const std::optional<Computer>& chosen = computers_[team];
    if (!chosen) {
        return std::nullopt;
    }

    return chosen->player;
}

bool MatchTeams::played_by_bot(std::size_t team) const { return played_by(team) == ComputerPlayer::BAIT_AND_TACKLE; }

void MatchTeams::step_player(std::size_t team, match_setup::StepWay way) {
    std::optional<Computer>& chosen = computers_.at(team);
    if (saved_computer(team)) {
        return;
    }

    // The player, the bot, WA's computer, and round again.
    const bool up = way == match_setup::StepWay::UP;
    if (!chosen) {
        chosen = Computer{.player = up ? ComputerPlayer::BAIT_AND_TACKLE : ComputerPlayer::WA,
                          .bot = BotLevel::MEDIUM,
                          .personality = BotPersonality::BALANCED,
                          .cpu_level = FIRST_CPU_LEVEL};
    } else if ((chosen->player == ComputerPlayer::BAIT_AND_TACKLE) == up) {
        chosen->player = up ? ComputerPlayer::WA : ComputerPlayer::BAIT_AND_TACKLE;
    } else {
        chosen.reset();
    }
}

BotLevel MatchTeams::bot_level(std::size_t team) const {
    if (team >= computers_.size()) {
        return BotLevel::MEDIUM;
    }

    const std::optional<Computer>& chosen = computers_[team];
    return chosen ? chosen->bot : BotLevel::MEDIUM;
}

void MatchTeams::step_bot_level(std::size_t team, match_setup::StepWay way) {
    std::optional<Computer>& chosen = computers_.at(team);
    if (chosen) {
        const auto level = static_cast<std::int8_t>(chosen->bot);
        chosen->bot = static_cast<BotLevel>(stepped(level, way, static_cast<std::int8_t>(BotLevel::EASY),
                                                    static_cast<std::int8_t>(BotLevel::EXPERT), false));
    }
}

BotPersonality MatchTeams::bot_personality(std::size_t team) const {
    if (team >= computers_.size()) {
        return BotPersonality::BALANCED;
    }

    const std::optional<Computer>& chosen = computers_[team];
    return chosen ? chosen->personality : BotPersonality::BALANCED;
}

void MatchTeams::step_bot_personality(std::size_t team, match_setup::StepWay way) {
    std::optional<Computer>& chosen = computers_.at(team);
    if (chosen) {
        chosen->personality = static_cast<BotPersonality>(stepped(
            static_cast<std::int8_t>(chosen->personality), way, static_cast<std::int8_t>(BotPersonality::BALANCED),
            static_cast<std::int8_t>(BotPersonality::KNOCK_OFF_ARTIST), true));
    }
}

void MatchTeams::step_bot_rules(match_setup::StepWay way) {
    bot_rules_ = static_cast<BotRules>(stepped(static_cast<std::int8_t>(bot_rules_), way,
                                               static_cast<std::int8_t>(BotRules::NONE),
                                               static_cast<std::int8_t>(BotRules::BNG), true));
}

std::int8_t MatchTeams::cpu_level(std::size_t team) const {
    if (saved_computer(team)) {
        return static_cast<std::int8_t>(teams_[team].team.cpu_level);
    }

    if (team >= computers_.size()) {
        return FIRST_CPU_LEVEL;
    }

    const std::optional<Computer>& chosen = computers_[team];
    return chosen ? chosen->cpu_level : FIRST_CPU_LEVEL;
}

void MatchTeams::step_cpu_level(std::size_t team, match_setup::StepWay way) {
    std::optional<Computer>& chosen = computers_.at(team);
    if (chosen && !saved_computer(team)) {
        chosen->cpu_level = stepped(chosen->cpu_level, way, LEAST_CPU_LEVEL, MOST_CPU_LEVEL, false);
    }
}

std::vector<match_setup::LiveTeam> MatchTeams::live_teams() const {
    std::vector<match_setup::LiveTeam> live = teams_;
    for (std::size_t team = 0; team < live.size(); ++team) {
        if (!saved_computer(team) && played_by(team) == ComputerPlayer::WA) {
            live[team].team.cpu_level = static_cast<std::uint8_t>(cpu_level(team));
        }
    }

    return live;
}

void MatchTeams::saved_again(std::int8_t store_index, const assets::Team& team) {
    const auto in = std::ranges::find(teams_, store_index, &match_setup::LiveTeam::store_index);
    if (in != teams_.end()) {
        in->team = team;
    }
}

void MatchTeams::step_colour(std::size_t team, match_setup::StepWay way, bool bt) {
    std::int8_t& colour = teams_.at(team).alliance;
    const std::int8_t colours = bt || past_wa() ? TEAM_COLOURS : WA_TEAM_COLOURS;
    colour = stepped(colour, way, 0, static_cast<std::int8_t>(colours - 1), true);
}

void MatchTeams::step_worms(std::size_t team, match_setup::StepWay way) {
    std::int8_t& worms = teams_.at(team).worm_count;
    worms = stepped(worms, way, 1, MOST_WORMS, false);
}

void MatchTeams::step_handicap(std::size_t team, match_setup::StepWay way) {
    std::int8_t& handicap = teams_.at(team).handicap;
    handicap = stepped(handicap, way, LEAST_HANDICAP, MOST_HANDICAP, true);
}

std::expected<SavedTeams, std::string> read_saved_teams(const std::filesystem::path& game_folder) {
    const auto store = TeamStore::read(game_folder);
    if (!store) {
        return std::unexpected(store.error());
    }

    const auto teams = store->teams();
    return SavedTeams{.teams = std::vector<assets::Team>(teams.begin(), teams.end()),
                      .can_save = store->can_save(),
                      .found = store->found()};
}

}  // namespace wh::game
