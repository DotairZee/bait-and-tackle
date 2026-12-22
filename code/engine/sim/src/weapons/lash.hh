// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Tasty Worm Lick and Worm Stinger (Worms W.M.D), never in a WA
// match: a tongue that licks the worms in front of it, and a tail that leaves
// stingers along its way. Each lashes out from its worm along the aim, up to the
// land.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t LICK_REACH = 90;  // pixels
inline constexpr std::int32_t LICKS = 6;
inline constexpr std::int32_t LICK_FRAMES = 5;  // from one lick to the next
inline constexpr std::int32_t LICK_DAMAGE = 20;
inline constexpr std::int32_t LICKS_A_WORM = 2;  // that hurt it
inline constexpr std::int32_t LICK_WIDTH = 12;   // pixels to each side

inline constexpr std::int32_t TAIL_REACH = 130;
inline constexpr std::int32_t STINGERS = 4;
inline constexpr std::int32_t STINGER_DAMAGE = 20;
inline constexpr std::int32_t STINGER_REACH = 20;

// Its frame. False once it is over.
[[nodiscard]] bool lash_frame(Projectile& projectile, MatchDelivery& delivery);

// A stinger has fallen on land.
void stick_stinger(Projectile& projectile, MatchDelivery& delivery);

// One that sticks in the land. False once it has sunk.
[[nodiscard]] bool stinger_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
