// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Termites (Worms 2: Armageddon, Worms Reloaded), never in a
// WA match: let go in threes, each digs a winding tunnel a worm can walk
// through, keeping to the land, and is then gone. They do no harm.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// A tunnel is as long as Reloaded's, 100 of its units: 312 pixels at two
// pixels a frame, in arcs of 12 pixels each turning by up to half a radian.
inline constexpr std::int32_t TERMITE_PIXELS_A_FRAME = 2;
inline constexpr std::int32_t TERMITE_FRAMES = 312 / TERMITE_PIXELS_A_FRAME;
inline constexpr std::int32_t TERMITE_ARC_FRAMES = 12 / TERMITE_PIXELS_A_FRAME;
inline constexpr std::int32_t TERMITE_ARC_TURN = 0x145F;
// The first of a pack sets off 10 degrees down from level, and each after it
// 30 more, so their tunnels part.
inline constexpr std::int32_t TERMITE_FIRST_DEGREES = 10;
inline constexpr std::int32_t TERMITE_PART_DEGREES = 30;

// It has touched land: it starts to dig, the way its worm faced.
void start_digging(Projectile& projectile, MatchDelivery& delivery);

// A frame of it digging. False once its tunnel is done, or there is no land
// left to dig: the caller destroys it without a blast.
[[nodiscard]] bool termite_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
