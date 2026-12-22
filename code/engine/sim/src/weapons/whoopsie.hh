// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Whoopsie Cushion (Worms Clan Wars), never in a WA match: it
// bounces about for a long time, letting out a puff of poison gas four times a
// second while it moves, and blows up where it lies still.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t WHOOPSIE_BOUNCE_PERCENT = 75;
inline constexpr std::int32_t WHOOPSIE_PUFF_FRAMES = FRAMES_A_SECOND / 4;
inline constexpr std::int32_t WHOOPSIE_POISON = 5;
inline constexpr std::int32_t WHOOPSIE_BLAST = 20;
// The gas of its blast reaches this far, across plus down.
inline constexpr std::int32_t WHOOPSIE_REACH = 60;
// Still moving after this long, it blows up all the same.
inline constexpr std::int32_t WHOOPSIE_MOST_MS = 15000;

// Its frame, besides its flight.
void whoopsie_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
