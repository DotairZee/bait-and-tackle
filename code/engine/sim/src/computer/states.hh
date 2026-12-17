// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's states that finish their work within the frame
// (states.cc), and the answers it asks for again in the middle of one.
#pragma once

#include <match/handlers.hh>

#include <cstdint>

namespace wh::sim {

// The computer's states (ComputerBlock::state).
enum class ComputerState : std::int32_t {
    START = 100,          // the turn's planning starts again
    DONE = 101,           // it gives up the turn
    WALK = 102,           // it walks its path
    PREPARE_SHOT = 103,   // its aim strays by its skill; the weapon and fuse are chosen
    AIM = 104,            // it faces and aims, a key a frame
    CHARGE = 105,         // it holds fire until the power is reached
    SHOT = 106,           // the shot is fired
    WAIT_STILL = 107,     // until its worm stands still
    AIM_LINE = 108,       // a straight shot's aim strays by its skill
    PLACE_WEAPON = 111,   // it sets a placed weapon down
    AIM_STRIKE = 114,     // a strike's target strays by its skill
    TARGET = 117,         // it chooses its weapon and the cursor's target
    TARGET_CHOSEN = 118,
    CLOSE_BLOW = 120,     // it strikes a close-combat blow
    PLAN = 123,           // it decides what to do
    NEXT_WORM = 124,      // it presses the worm select key
    CARRY_OUT = 125,      // it carries out its plan
    GIVE_UP = 126,        // it ends the turn
};

// Whether a worm in this state walks, turns and aims.
[[nodiscard]] bool worm_can_act(std::int32_t state);

// Moves to `state`, whose work waits ten frames.
void enter_state(ComputerBlock& block, ComputerState state);

// The worm's and the team's answers asked for again (decide.cc).
void ask_team(const TeamBlock& team, ComputerAnswer& answer);
void ask_worm(const Worm& worm, ComputerAnswer& answer);

// The states' work. Each runs once in a frame.
void start_planning(ComputerBlock& block);
void wait_still(ComputerBlock& block);
void press_next_worm(ComputerBlock& block);
void give_up(ComputerBlock& block);
void choose_target(ComputerBlock& block);
void prepare_shot(ComputerBlock& block, MatchState& match);
void aim(ComputerBlock& block, MatchState& match);
void charge(ComputerBlock& block, MatchState& match);

// Walking (walk.cc): a walk to a spot starts, or the state after it when
// the spot's walk is empty (false then); state WALK follows it a step a
// frame.
bool begin_walk(ComputerBlock& block, const ComputerSpot& spot, ComputerState then);
void follow_walk(ComputerBlock& block, MatchState& match);

}  // namespace wh::sim
