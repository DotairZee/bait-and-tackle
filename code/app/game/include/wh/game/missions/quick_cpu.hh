// SPDX-License-Identifier: GPL-3.0-or-later
// WA.exe's Quick CPU, on the Single player screen: a team of the language's
// own against one computer team, on the built-in Intermediate and a random
// map, a match that counts for nothing.
#pragma once

#include <wh/assets/game_files/builtin_schemes.hh>
#include <wh/game/match/match.hh>

#include <cstdint>
#include <filesystem>

namespace wh::game {

// The worms of each side.
inline constexpr std::int8_t QUICK_CPU_WORMS = 4;
// The computer team's player byte, which WA's computer plays with skill 99:
// no level of the team editor's gives it.
inline constexpr std::int8_t QUICK_CPU_PLAYER = -99;

// The match WA's Quick CPU starts, from the installed game in `game_folder`:
// - the player's team, none of the store's: the language's TEAM_HUMAN with
//   its four worms' names (TEAM_HUMAN_WORM_1 to 4), in alliance 0, with the
//   voice of the player's country, no fanfare, grave 1 and the flag the lobby
//   gives the player (lobby_flag): English and the United Kingdom's while
//   WORMHEAD's player has no country;
// - the computer team of the first place (computer_team's names, voice and
//   fanfare) of four worms at player byte QUICK_CPU_PLAYER, in alliance 1,
//   with grave 2 and the flag of computer level 5.
// On the built-in Intermediate as it is, on a random map from the seed
// Deathmatch's takes from `random` (deathmatch_seed), WA's computer playing
// the computer team.
[[nodiscard]] LocalChoices quick_cpu_choices(const std::filesystem::path& game_folder,
                                             const assets::BuiltinSchemes& builtins, std::uint32_t random);

}  // namespace wh::game
