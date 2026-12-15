// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot's turns on the Ninja Rope: a rope turn built a short move at a time,
// each move played on in a copy of the match taken where the last one left
// off, the best few kept after each move, and the best of them let go and
// judged as any turn is.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/sim/state/match_state.hh>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::bot {

// The frames each move on the rope holds its keys.
inline constexpr std::int32_t ROPE_MOVE_FRAMES = 20;
// The frames of moves a rope turn makes at most: a turn of 15 seconds, the
// rope fights' usual time.
inline constexpr std::int32_t ROPE_MOST_FRAMES = 750;
// The rope turns kept after each move.
inline constexpr std::size_t ROPE_BEAM = 4;
// The rope turns kept after each move that are let go and judged.
inline constexpr std::size_t ROPE_ENDED_EACH_MOVE = 2;
// The best judged rope turns the search gives back.
inline constexpr std::size_t ROPE_BEST = 2;

// The moves a rope turn is built of, each ROPE_MOVE_FRAMES long: a swing
// either way, winding in or letting out with it or alone, and hanging
// still. A plan's words name the move.
[[nodiscard]] std::vector<Plan> rope_moves();

// The end of a rope turn: its steps, and the frames watching it took.
struct RopeEnd {
    std::vector<Step> steps;
    // Whether the turn ends by itself or by the steps; else only its time
    // ends it, and a turn with no time limit never would.
    bool ends_turn = false;
    std::int64_t frames = 0;
};

// The end of a rope turn from `from`, watched in a copy of the match: the
// rope let go with the Space bar if the worm hangs on it (on the rope the
// fire and jump keys swap), and if the turn goes on once the worm stands,
// the turn skipped, if its team may skip.
[[nodiscard]] RopeEnd rope_end(const Moment& from, Turn turn);

struct RopeOptions {
    std::int64_t most_frames = 0;
    // Set from another thread, the search stops at its next move.
    const std::atomic<bool>* stop = nullptr;
    Judging judging = Judging::POSITION;
};

struct RopeTurns {
    std::vector<Plan> plans;  // the best judged first
    std::size_t tried = 0;    // the throws, moves and ends rehearsed
    std::int64_t frames = 0;
};

// The best rope turns for `turn`'s worm from `from`, within `options`: none
// if the rope catches at no aim or the team cannot choose it.
[[nodiscard]] RopeTurns rope_turns(const Moment& from, Turn turn, const RopeOptions& options);

}  // namespace wh::bot
