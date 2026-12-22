// SPDX-License-Identifier: GPL-3.0-or-later
// Where Bait & Tackle's shots that act on their own are in what they do, as
// their blocks keep it, for the simulation and for whatever draws them.
#pragma once

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// How long a beam or a ring is shown (Flight::SHOWN): a third of a second.
inline constexpr std::int32_t SHOWN_FRAMES = 16;

// How far the Tasty Worm Lick's tongue or the Worm Stinger's tail is out, in
// 256ths of its reach.
inline constexpr std::int32_t LASH_WHOLE = 256;
[[nodiscard]] std::int32_t lash_out(const ProjectileBlock& block);

// Whether it is the Worm Stinger's tail.
[[nodiscard]] bool is_tail(const ProjectileBlock& block);

// Where Boggy B's sight is, from the point its worm chose, in pixels; and how
// long his grenade takes to land.
inline constexpr std::int32_t BOGGY_FALL_FRAMES = 2 * FRAMES_A_SECOND;
[[nodiscard]] std::int32_t boggy_sway(const ProjectileBlock& block);

// The Winged Monkey sets down his oil drum after half a second, and flies off.
inline constexpr std::int32_t MONKEY_ARRIVES_FRAMES = FRAMES_A_SECOND / 2;

// The turns a set W1 Rocket still waits.
[[nodiscard]] std::int32_t rocket_turns_left(const MatchState& match, const ProjectileBlock& block);

}  // namespace wh::sim
