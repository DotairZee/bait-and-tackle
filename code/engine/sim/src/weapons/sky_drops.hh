// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons called down on a point, never in a WA match: Boggy B,
// the Winged Monkey, the Crate Strike and the Bovine Blitz (Worms Clan Wars),
// and the W1 Rocket (Worms W.M.D).
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// Boggy B sways this far to each side, once in this many frames, and throws by
// himself after five seconds. His grenade lands two seconds after he threw it.
inline constexpr std::int32_t BOGGY_SWAY = 38;  // pixels
inline constexpr std::int32_t BOGGY_SWING_FRAMES = 2 * FRAMES_A_SECOND;
inline constexpr std::int32_t BOGGY_WAITS_FRAMES = 5 * FRAMES_A_SECOND;
inline constexpr std::int32_t BOGGY_BLAST = 45;

// The monkey is gone after two seconds.
inline constexpr std::int32_t MONKEY_FRAMES = 2 * FRAMES_A_SECOND;

inline constexpr std::int32_t STRIKE_CRATES = 5;
inline constexpr std::int32_t STRIKE_CRATE_GAP = 38;  // pixels

inline constexpr std::int32_t BLITZ_COWS = 5;
inline constexpr std::int32_t BLITZ_GAP_FRAMES = 2 * FRAMES_A_SECOND / 5;
inline constexpr std::int32_t BLITZ_SPEED = 5;     // pixels a frame
inline constexpr std::int32_t BLITZ_LIFT = 180;    // pixels over its target at most, in the player's sight
inline constexpr std::int32_t BLITZ_RUN_UP = 500;  // pixels to each side of its target
inline constexpr std::int32_t COW_BLAST = 55;
inline constexpr std::int32_t COW_GLIDE_FRAMES = 144 * FRAMES_A_SECOND / 100;

inline constexpr std::int32_t ROCKET_MOST_TURNS = 5;
inline constexpr std::int32_t ROCKET_BLAST = 20;
inline constexpr std::int32_t ROCKET_FLAMES = 32;

// Their frames. False once each is over.
[[nodiscard]] bool boggy_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool monkey_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool crate_strike_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool blitz_frame(Projectile& projectile, MatchDelivery& delivery);

// Its worm's fire key: he throws, or the next cow goes.
void throw_from_rope(Projectile& projectile);
void drop_cow(Projectile& projectile, MatchDelivery& delivery);

// A cow's frame, besides its flight: it glides with the wind, then falls.
void cow_frame(Projectile& projectile);

// The rocket is set for as many turns as its worm's fuse setting says, and
// waits. False once it is on its way.
void set_rocket(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool rocket_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
