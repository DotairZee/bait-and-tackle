// SPDX-License-Identifier: GPL-3.0-or-later
#include <online/own_teams.hh>

#include <wh/game/match/match_teams.hh>
#include <wh/wormnet/lobby/lobby_rows.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace wh::app {

std::size_t count_own_teams(std::span<const wormnet::LobbyTeamRow> teams, std::string_view owner) {
    return static_cast<std::size_t>(std::ranges::count(teams, owner, &wormnet::LobbyTeamRow::owner));
}

std::optional<wormnet::LobbyTeamRow> last_own_team(std::span<const wormnet::LobbyTeamRow> teams,
                                                   std::string_view owner) {
    const auto last = std::ranges::find_last(teams, owner, &wormnet::LobbyTeamRow::owner);
    return last.empty() ? std::nullopt : std::optional(last.front());
}

std::optional<std::int32_t> step_to_own_side(std::span<const wormnet::LobbyTeamRow> teams, std::string_view name) {
    const auto team = std::ranges::find(teams, name, &wormnet::LobbyTeamRow::name);
    if (team == teams.end() || std::ranges::count(teams, team->colour, &wormnet::LobbyTeamRow::colour) == 1) {
        return std::nullopt;
    }

    // As many colours as the most teams, two of them in one: one is free, and
    // with six teams or fewer it is one of WA.exe's six.
    for (std::int32_t colour = 0; colour < game::TEAM_COLOURS; ++colour) {
        if (!std::ranges::contains(teams, colour, &wormnet::LobbyTeamRow::colour)) {
            return colour - std::int32_t{team->colour};
        }
    }

    return std::nullopt;
}

}  // namespace wh::app
