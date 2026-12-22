// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Teleport Gun's bolt (Worms Revolution, Worms Clan Wars), never
// in a WA match: it flies straight, without wind or weight, and its worm comes
// out at the last place on its way where it fits, or fits a little above.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t BOLT_FLIES_MS = 1800;
// How far above its bolt a worm may come out, in pixels.
inline constexpr std::int32_t BOLT_LIFT = 12;

// Its frame, besides its flight.
void bolt_frame(Projectile& projectile, MatchDelivery& delivery);

// It has struck something or its time is up: its worm follows it.
void follow_bolt(const Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
