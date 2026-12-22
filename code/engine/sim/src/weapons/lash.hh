// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Tasty Worm Lick and Worm Stinger (Worms W.M.D), never in a WA
// match: a tongue that leaves sticky blobs along its way, which go off one after
// another three seconds later, and a tail that leaves stingers. Each lashes out
// from its worm along the aim, up to the land.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t LICK_REACH = 90;  // pixels
inline constexpr std::int32_t LICK_BLOBS = 6;
inline constexpr std::int32_t LICK_BLOB_FRAMES = 5;      // from one to the next
inline constexpr std::int32_t LICK_BLOB_FUSE_MS = 3000;  // the first one's...
inline constexpr std::int32_t LICK_BLOB_GAP_MS = 150;    // ...and each next one's is longer
inline constexpr std::int32_t LICK_BLOB_BLAST = 20;
// The most all of one lick's blobs take of a worm.
inline constexpr std::int32_t LICK_MOST = 40;

inline constexpr std::int32_t TAIL_REACH = 130;
inline constexpr std::int32_t STINGERS = 4;
inline constexpr std::int32_t STINGER_DAMAGE = 20;
inline constexpr std::int32_t STINGER_REACH = 20;
inline constexpr std::int32_t STINGER_ARMS_FRAMES = FRAMES_A_SECOND / 4;

// Its frame. False once it is over.
[[nodiscard]] bool lash_frame(Projectile& projectile, MatchDelivery& delivery);

// Whether a shot is a blob of the lick.
[[nodiscard]] bool is_lick_blob(const ShotConfig& shot);

// What a hit of `hit` does to a worm, where a blob going off does it: no more
// than its lick has left to take of that worm.
[[nodiscard]] std::int32_t licked_hit(MatchState& match, const WormBlock& worm, std::int32_t hit);

// A stinger has fallen on land.
void stick_stinger(Projectile& projectile, MatchDelivery& delivery);

// One that sticks in the land. False once it has sunk.
[[nodiscard]] bool stinger_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
