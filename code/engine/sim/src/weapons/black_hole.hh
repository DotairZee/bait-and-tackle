// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Black Hole Grenade (Worms 3, Worms 4), never in a WA
// match: a heavy container, thrown as the Grenade is, opens a vortex where it
// comes to rest. The vortex stays for three turns, reaching further each turn,
// and pulls in the worms, mines and oil drums in its reach; what reaches its
// middle is gone.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// The vortex's three turns, counted from the turn it opens in.
inline constexpr std::int32_t BLACK_HOLE_TURNS = 3;
// Each turn it pulls for three seconds, from when it opens and from the start
// of each turn after.
inline constexpr std::int32_t BLACK_HOLE_PULL_FRAMES = 150;
// Its reach, in pixels from its middle: 60 in the turn it opens, 30 more each
// turn after.
inline constexpr std::int32_t BLACK_HOLE_REACH = 60;
inline constexpr std::int32_t BLACK_HOLE_REACH_GROWTH = 30;
// What comes this close to its middle is swallowed.
inline constexpr std::int32_t BLACK_HOLE_SWALLOW = 10;
// The pull, in 16.16 pixels a frame added to the speed of what it pulls: a
// quarter of a pixel a frame, which lifts a worm off the ground.
inline constexpr std::int32_t BLACK_HOLE_PULL = 0x4000;

// The container comes to rest and the vortex opens there: it holds still and
// its team hears that its shot is gone, so the turn may end while it stays.
void open_black_hole(Projectile& projectile, MatchDelivery& delivery);

// A frame of the open vortex. False once its turns are over: it no longer
// counts as its team's shot, and the caller destroys it.
[[nodiscard]] bool black_hole_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
