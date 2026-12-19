// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Black Hole Grenade (Worms 3, Worms 4), never in a WA
// match: a heavy container, thrown as the Grenade is, opens a vortex where it
// comes to rest. The vortex stays for three turns, reaching further each turn,
// and pulls in the worms, mines, oil drums, crates, gravestones and fires in
// its reach; what reaches its middle is gone. Explosions wear it down and can
// close it early, and at most four are open at once.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// The vortex's three turns, counted from the turn it opens in.
inline constexpr std::int32_t BLACK_HOLE_TURNS = 3;
// It pulls for three seconds as it opens, and again once each of its turns
// ends, before the next team has its turn; the next turn waits for the pull.
inline constexpr std::int32_t BLACK_HOLE_PULL_FRAMES = 150;
// Its reach, in pixels from its middle: 60 as it opens, 30 more for each
// turn after, so 90 at the end of its first turn and 120 at the end of its
// second.
inline constexpr std::int32_t BLACK_HOLE_REACH = 60;
inline constexpr std::int32_t BLACK_HOLE_REACH_GROWTH = 30;
// What comes this close to its middle is swallowed.
inline constexpr std::int32_t BLACK_HOLE_SWALLOW = 10;
// The pull, in 16.16 pixels a frame added to the speed of what it pulls: a
// quarter of a pixel a frame, which lifts a worm off the ground.
inline constexpr std::int32_t BLACK_HOLE_PULL = 0x4000;

// Its health: what explosions take from it, as they would from a worm where
// it is. At none it closes.
inline constexpr std::int32_t BLACK_HOLE_HEALTH = 50;
// The most vortices open at once: a fifth closes the one open longest.
inline constexpr std::int32_t BLACK_HOLE_MOST_OPEN = 4;

// The container comes to rest and the vortex opens there: it holds still and
// its team hears that its shot is gone, so the turn may end while it stays.
void open_black_hole(Projectile& projectile, MatchDelivery& delivery);

// Message EXPLOSION while it is open: the blast is taken from its health.
void black_hole_blasted(Projectile& projectile, const Message& message, MatchDelivery& delivery);

// A frame of the open vortex. False once its turns are over or its health is gone: it no longer
// counts as its team's shot, and the caller destroys it.
[[nodiscard]] bool black_hole_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
