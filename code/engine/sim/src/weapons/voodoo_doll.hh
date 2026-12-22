// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Voodoo Doll (Worms Battle Islands), never in a WA match: it
// stands where it comes to rest, and an enemy worm whose turn it is takes all
// the harm that is done to it.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t VOODOO_HEALTH = 100;

// It has come to rest.
void stand_doll(Projectile& projectile, MatchDelivery& delivery);

// Its frame. False once it has sunk.
[[nodiscard]] bool doll_frame(Projectile& projectile, MatchDelivery& delivery);

// Harm to it, which the worm whose turn it is feels if it is an enemy's.
void harm_doll(Projectile& projectile, std::int32_t harm, MatchDelivery& delivery);

}  // namespace wh::sim
