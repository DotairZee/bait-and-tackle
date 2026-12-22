// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Tasty Worm Lick and Worm Stinger (Worms W.M.D), never in a WA
// match: a string of balls or of barbs on a cord, launched as the Bazooka's
// shell is, one after another along the same way. The cord holds each to the
// one ahead of it. The first sticks where it touches land, and the others lie
// down behind it. The Lick's go off one after another three seconds later; the
// Stinger's stay, and sting the worms that come near.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <cstddef>
#include <cstdint>

namespace wh::sim {

// What one of a chain carries (Fragments::CHAIN).
namespace chain_fragment {
inline constexpr std::size_t LEFT = 2;   // still to be let go after it
inline constexpr std::size_t PLACE = 4;  // its own place in the chain, from 0
}  // namespace chain_fragment

// The most cord between two of them, in pixels: the next is let go when there
// is no more, or after this long.
inline constexpr std::int32_t CHAIN_CORD = 40;
inline constexpr std::int32_t CHAIN_GAP_FRAMES = FRAMES_A_SECOND / 4;

inline constexpr std::int32_t LICK_BALLS = 6;
inline constexpr std::int32_t LICK_FUSE_MS = 3000;  // the first one's once it lies...
inline constexpr std::int32_t LICK_GAP_MS = 150;    // ...and each next one's is longer
inline constexpr std::int32_t LICK_BLAST = 20;
// The most all of one lick's balls take of a worm.
inline constexpr std::int32_t LICK_MOST = 40;

inline constexpr std::int32_t STINGERS = 4;
inline constexpr std::int32_t STINGER_DAMAGE = 20;
inline constexpr std::int32_t STINGER_REACH = 20;
inline constexpr std::int32_t STINGER_ARMS_FRAMES = FRAMES_A_SECOND;

// Whether the shot sticks to the land it touches.
[[nodiscard]] constexpr bool sticks_to_land(Flight flight) {
    return flight == Flight::STICKY || flight == Flight::STINGER;
}

// One of a chain on its way, before it moves: it lets go the next, and the cord
// holds it to the one ahead.
void chain_frame(Projectile& projectile, MatchDelivery& delivery);

// It has let go all that come after it.
[[nodiscard]] bool chain_let_go(const ProjectileBlock& block);

// Whether a shot is a ball of the lick.
[[nodiscard]] bool is_lick_ball(const ShotConfig& shot);

// What a hit of `hit` does to a worm, where a ball going off does it: no more
// than its lick has left to take of that worm.
[[nodiscard]] std::int32_t licked_hit(MatchState& match, const WormBlock& worm, std::int32_t hit);

// A stinger lies on land.
void stick_stinger(Projectile& projectile, MatchDelivery& delivery);

// One that lies there. Once the whole chain does, any worm within reach of one
// of them sets them all off: each worm near them is stung once, and the chain
// is used up. False once it is gone.
[[nodiscard]] bool stinger_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
