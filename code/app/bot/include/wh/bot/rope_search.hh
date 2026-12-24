// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot's turns on the Ninja Rope: a rope turn built a short move at a time,
// each move played on in a copy of the match taken where the last one left
// off, and the best few kept after each move. As players do, a turn may let
// go and throw the rope again in the air, again and again, each swing short,
// and it ends with a weapon fired from the rope: a mine dropped on an enemy
// below, a grenade or a bazooka shot launched along the swing. Where the
// worm could reach an enemy with one, it is fired, the turn played to its
// end and judged as any turn is. A worm let go that flies into an enemy
// knocks it, and a strong knock is judged as a turn too.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/reach.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace wh::bot {

// The frames each swing on the rope holds its keys: players' swings
// between throws last 18 frames or so.
inline constexpr std::int32_t ROPE_MOVE_FRAMES = 8;
// The frames a worm let go of the rope flies before it throws it again,
// facing either way.
inline constexpr std::array ROPE_FLIGHTS{4, 10};
// The frames a rope thrown in the air may take to catch.
inline constexpr std::int32_t ROPE_CATCH_MOST = 40;
// The frames of moves a rope turn makes at most: a turn of 15 seconds, the
// rope fights' usual time.
inline constexpr std::int32_t ROPE_MOST_FRAMES = 750;
// The rope turns kept after each move, of the ROPE_FLOWN best that are let
// go in a copy to see where they would fly.
inline constexpr std::size_t ROPE_BEAM = 4;
inline constexpr std::size_t ROPE_FLOWN = 8;
// The best judged rope turns the search gives back.
inline constexpr std::size_t ROPE_BEST = 2;
// The places a search stands the worm at with its crate taken, at most.
inline constexpr std::size_t ROPE_TAKEN = 4;

// The moves a rope turn is built of: a swing either way, winding in or
// letting out with it or alone, and hanging still, each ROPE_MOVE_FRAMES
// long with no gap between one and the next; and letting go, flying a few
// frames facing either way and throwing the rope again, until it catches.
// A plan's words name the move.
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
    // Asked at each move, if given: whether the search has had its time.
    std::function<bool()> enough = {};
    Taste taste = {};
    // A turn that breaks one of these is left out, where the moment the
    // search starts from has a record (Moment::record). While they ask for a
    // crate the worm swings to the nearest, round the land in between, and
    // only then at an enemy worm; and where they ask for attacks from the
    // rope, all the weapons that can be used there are.
    RuleSet rules = {};
    // The throws to begin with: one in `throws_of`, from `throws_from` on,
    // so that a few searches may share them out.
    std::size_t throws_from = 0;
    std::size_t throws_of = 1;
};

struct RopeTurns {
    std::vector<Plan> plans;  // the best judged first
    std::size_t tried = 0;    // the throws, moves and ends rehearsed
    std::int64_t frames = 0;
    // Where the worm came to stand in its own turn with the crate the rules
    // ask for taken, the best few.
    std::vector<Spot> taken;
};

// The best rope turns for `turn`'s worm from `from`, within `options`: none
// if the rope catches at no aim, or the team cannot choose it or has no
// bazooka, grenade or mine to fire from it.
[[nodiscard]] RopeTurns rope_turns(const Moment& from, Turn turn, const RopeOptions& options);

}  // namespace wh::bot
