// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/wormnet/lobby/lobby_rows.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace wh::app {

// The teams of one player in a lobby, who may bring several: people sharing a
// computer play one each, on their turns.

// How many of the lobby's `teams` are `owner`'s.
[[nodiscard]] std::size_t count_own_teams(std::span<const wormnet::LobbyTeamRow> teams, std::string_view owner);

// The last of `owner`'s teams in the lobby's order: the one that goes first as
// the player plays fewer. None without one.
[[nodiscard]] std::optional<wormnet::LobbyTeamRow> last_own_team(std::span<const wormnet::LobbyTeamRow> teams,
                                                                 std::string_view owner);

// The step of its colour that makes the team `name` a side of its own, in the
// first colour no team has: none for a team already alone in its colour, or
// not in the lobby. WA.exe puts a player's second team in the first one's
// colour, so as its ally; a team the app brings starts as its own side, and
// teams stepped to one colour are allies as ever.
[[nodiscard]] std::optional<std::int32_t> step_to_own_side(std::span<const wormnet::LobbyTeamRow> teams,
                                                           std::string_view name);

}  // namespace wh::app
