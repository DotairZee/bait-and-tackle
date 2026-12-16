// SPDX-License-Identifier: GPL-3.0-or-later
// The computer player's life: made when a team with no player starts its
// turn, a slice of thinking each frame, its keys to the manager, and its
// end when the turn ends or it gives up.
#pragma once

#include <match/handlers.hh>

#include <cstdint>
#include <vector>

namespace wh::sim {

// Gives `team` (a team object with no player) its computer for the turn,
// last among the team's children: its skill from the player byte, its level
// from the team's, and its generator seeded with the match's state.
ObjectId construct_computer(MatchState& match, ObjectId team);

// The team's turn ended: its computer goes at once, or, when the turn ended
// on one of the computer's own commands, after that command's slice.
void end_computer_turn(MatchState& match, std::int32_t team);

// Steps the computer's own generator (a 32-bit step that wraps) and gives
// its new state.
[[nodiscard]] std::uint32_t step_computer_random(ComputerBlock& block);

// The worm whose turn it is in the team's record, 0 for none.
[[nodiscard]] std::int32_t computer_turn_worm(MatchState& match, std::int32_t team);

// The commands the computer's keys this step (its block's command) give,
// in the order they are pressed.
[[nodiscard]] std::vector<ComputerCommand> computer_keys(MatchState& match, const ComputerBlock& block);

// Presses them: each goes to the manager at once, as a player's key does,
// but from the computer. While one is with the manager, the turn ending
// marks the computer to go after the slice instead of at once.
void press_computer_keys(Computer& computer, MatchDelivery& delivery);

}  // namespace wh::sim
