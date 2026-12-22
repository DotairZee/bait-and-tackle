// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Unwanted Present (Worms W.M.D), never in a WA match: set down
// in front of its worm, it goes off after as many turns as the worm's fuse
// setting says, the harder the longer it waited.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// One to five turns; W.M.D's 75 damage after one, 5 more for each turn on.
inline constexpr std::int32_t PRESENT_MOST_TURNS = 5;
inline constexpr std::int32_t PRESENT_DAMAGE = 70;
inline constexpr std::int32_t PRESENT_DAMAGE_A_TURN = 5;

// It has come to rest (PRESENT_WAITING): its block's heading is the turn it
// goes off after, and its fuse a second for each turn left, which its label
// shows.
void leave_present(Projectile& projectile, MatchDelivery& delivery);

// The turns until it goes off, the one that runs among them, for whatever
// draws it; in the turn it was set down in, all it was given.
[[nodiscard]] std::int32_t present_turns_left(const MatchState& match, const ProjectileBlock& block);

// A frame of it. False once it has sunk.
[[nodiscard]] bool present_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
