// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's OMG Strike (Worms W.M.D), never in a WA match: a beam called
// down from above on a point. It takes a second to arrive, burns straight
// down through the land past the point, and does 80 damage to every worm it
// sweeps over; mines, oil drums and crates in it go off.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// W.M.D's damage; its beam's width and reach past the point brought to WA's
// scale, in pixels to each side and below.
inline constexpr std::int32_t LASER_DAMAGE = 80;
inline constexpr std::int32_t LASER_HALF_WIDTH = 40;
inline constexpr std::int32_t LASER_PAST_TARGET = 160;
// A second until it arrives, 24 pixels a frame on its way down, and half a
// second burning once it has.
inline constexpr std::int32_t LASER_CHARGE_FRAMES = FRAMES_A_SECOND;
inline constexpr std::int32_t LASER_PIXELS_A_FRAME = 24;
inline constexpr std::int32_t LASER_LINGER_FRAMES = FRAMES_A_SECOND / 2;

// A frame of the beam. False once it has burned out: the caller destroys it
// without a blast.
[[nodiscard]] bool laser_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
