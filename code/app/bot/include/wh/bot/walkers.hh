// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- the team's walkers on the run (the Sheep and those like it), as a
// player with a finger on the fire key watches them: what setting them off
// from where they are now would do. Read off the match as it stands alone:
// where the walkers and the worms are, how big the weapon's blast is, and
// whether a worm it throws has water to fall in.
#pragma once

#include <wh/ids/weapon.hh>
#include <wh/sim/state/match_state.hh>

#include <cstdint>
#include <optional>

namespace wh::bot {

// Whether `weapon` lets go a walker its team's fire key sets off.
[[nodiscard]] bool set_off_running(ids::Weapon weapon);

// What the blasts of `team`'s walkers would do from where they are.
struct SetOff {
    std::int64_t value = 0;  // as judge_turn() counts health and kills (judge.hh)
    // The fire key throws the walker's rope first (the Sheep on a Rope): it is
    // pressed until the ropes are used up and the walker is set off.
    bool roped = false;
};

// None while the team has no walker its fire key sets off.
[[nodiscard]] std::optional<SetOff> set_off_now(const sim::MatchState& state, std::uint32_t team);

}  // namespace wh::bot
