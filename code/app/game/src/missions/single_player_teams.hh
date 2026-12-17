// SPDX-License-Identifier: GPL-3.0-or-later
// The teams WA's Single player screens put in their lobby themselves: the
// computer teams of Deathmatch and Quick CPU, and Quick CPU's own team, with
// the flags WA's lobby gives such a team.
#pragma once

#include <resources/match_language.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/match_setup/live_request.hh>

#include <cstddef>
#include <cstdint>

namespace wh::game {

// The flag WA's lobby gives a team the screen adds with player byte
// `player`, 0 or below: for a computer level of 1 to 5, (-player + 19) / 20,
// User\Flags\Default\cpuflag<level>.bww; else the player's country's flag,
// which WA takes from Windows' region, and the United Kingdom's for a player
// with no country, as WORMHEAD's player is (match_setup::PLAYER_COUNTRY). A
// flag that doesn't read is left blank, as WA leaves it.
[[nodiscard]] assets::FlagPicture lobby_flag(const filesystem::GameFolder& folder, std::int8_t player);

// The computer team in `place` (from 0): the language's TEAM_COMP names for
// that place, a worm's name only for each of its worms, the voice of the
// player's country and the game's scifisynth.wav fanfare, its flag as the
// lobby gives it; in alliance 1, with `worms` worms and
// player byte `player`. Its level is the one `player` rounds to, which makes
// it a computer team to the app.
[[nodiscard]] match_setup::LiveTeam computer_team(const MatchLanguage& language, const filesystem::GameFolder& folder,
                                                  std::size_t place, std::int8_t player, std::int8_t worms);

}  // namespace wh::game
