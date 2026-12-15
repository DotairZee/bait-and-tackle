// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- a turn of a real match: the bot picks its own item from what
// its team can choose, and how to use it, within a budget of rehearsed
// frames. First a coarse try of every item's plans, taken in turn so each
// item has its share of the budget; then the best few are tuned a step at a
// time (the aim, the power, a walk, a fuse, a point), with a walk before the
// shot and a retreat after it tried too. Where nothing is worth doing, the
// turn is skipped.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::bot {

// The rehearsed frames a turn's thought takes at most: about 15 seconds on
// a desktop of 2025.
inline constexpr std::int64_t DEFAULT_THINK_FRAMES = 2'500'000;

struct ThinkOptions {
    std::int64_t most_frames = DEFAULT_THINK_FRAMES;
    // Set from another thread, the thought stops at its next plan.
    const std::atomic<bool>* stop = nullptr;
    // How a turn counts where its worm ends. By its position, the turns
    // that only move the worm are tried too: a walk, a jump, a tunnel
    // burned or drilled, a girder between it and the nearest enemy worm.
    Judging judging = Judging::POSITION;
};

// The plan a turn plays, and what its rehearsal left as the next turn
// starts (or as the round ends): the teams' health and the match's checksum.
struct Thought {
    Plan plan;
    Weapon weapon = Weapon::NONE;
    std::int64_t value = 0;
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    std::size_t plans_tried = 0;
    std::int64_t frames = 0;
};

// Whether the arsenal planner ever plans with `weapon` as its turn's item:
// the weapons that hurt, not the tools, the utilities or Skip Go.
[[nodiscard]] bool attacks_with(Weapon weapon);

// The turn of `turn`'s worm from `from`, thought through within `options`.
[[nodiscard]] Thought think(const Moment& from, Turn turn, const ThinkOptions& options = {});

}  // namespace wh::bot
