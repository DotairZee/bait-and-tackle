// SPDX-License-Identifier: GPL-3.0-or-later
// When a Bait & Tackle match's sudden death starts, and how often its water
// rises (SuddenDeathRule). Under WA's own rule, in every WA match, nothing here
// counts or changes anything.
#pragma once

#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_state.hh>

#include <cstdint>

namespace wh::sim {

// The round starts: its worms and teams counted, and the milliseconds it plays
// for before sudden death, `round_ms` the scheme's.
[[nodiscard]] std::uint32_t start_sudden_death_pace(MatchState& match, std::uint32_t round_ms);

// Whether the rule counts turns, so that the round's time running out alone
// starts nothing.
[[nodiscard]] bool sudden_death_waits_for_turns(const MatchState& match);

// Whether the round's time is over: it has run out, and the turns the rule
// waits for have been played.
[[nodiscard]] bool round_time_over(const MatchState& match, const ManagerTurnBlock& turn);

// Whether sudden death starts now, between two turns, by a rule that counts
// them. Not where the scheme ends the round with its time.
[[nodiscard]] bool sudden_death_due(const MatchState& match, const ManagerTurnBlock& turn);

// Whether the match's lines warn, as a turn starts, that sudden death is near:
// three minutes from it as WA has it, or by turns in the last round of them.
[[nodiscard]] bool sudden_death_near(const MatchState& match, const ManagerTurnBlock& turn);

// A turn has started. Whether the water rises at its end once sudden death is
// on.
[[nodiscard]] bool count_sudden_death_turn(MatchState& match, const ManagerTurnBlock& turn);

}  // namespace wh::sim
