// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Drone (Worms W.M.D), never in a WA match: for eight seconds
// its worm's fire key lifts it and the turn keys push it along, and it brings
// its worm the crates it touches; then it falls. It hurts nobody.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t DRONE_FLIES_MS = 8000;
inline constexpr std::int32_t DRONE_GRAVITY_PERCENT = 20;

// Its first frame in the air: the turn keys are its own from now on.
void fly_by_keys(Projectile& projectile, MatchDelivery& delivery);

// Its frame, besides its flight.
void drone_frame(Projectile& projectile, MatchDelivery& delivery);

// Its time is up: it lets its keys go and falls, until it touches something.
void drone_falls(Projectile& projectile, MatchDelivery& delivery);

// It has come down, and is gone in a puff of smoke.
void drone_crashes(const Projectile& projectile, MatchDelivery& delivery);

// The turn keys, 1 to the right and -1 to the left, and the fire key.
void push_drone(Projectile& projectile, std::int32_t way);
void lift_drone(Projectile& projectile);

}  // namespace wh::sim
