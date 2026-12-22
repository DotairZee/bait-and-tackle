// SPDX-License-Identifier: GPL-3.0-or-later
// A new team as WA.exe's Team editor starts one.
#pragma once

#include <wh/assets/game_files/team.hh>
#include <wh/filesystem/game_folder.hh>

#include <cstdint>
#include <span>

namespace wh::game {

// A new team from `folder`: a cleared record, so no names and no
// statistics, then the editor's defaults: the flag of the United Kingdom,
// the default speech bank and fanfare, and Gravestone 1. A flag picture that
// doesn't read leaves the record's picture cleared.
[[nodiscard]] assets::Team new_team(const filesystem::GameFolder& folder);

// A new team ready to play, with no visit to the Team editor: "Team 2", or the
// first number from 2 that names none of `saved`, and its worms eight names in
// a row of the editor's random ones (random_name), from the one `draw` picks.
[[nodiscard]] assets::Team named_team(const filesystem::GameFolder& folder, std::span<const assets::Team> saved,
                                      std::uint32_t draw);

}  // namespace wh::game
