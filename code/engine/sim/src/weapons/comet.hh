// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Hailey's Comet (Worms 4), never in a WA match: a thrown beacon
// calls a comet down where it comes to rest. The comet comes slantwise from the
// sky, burns its way through the land, and blows up at the beacon's place.
#pragma once

#include <match/handlers.hh>
#include <weapons/bunker_buster.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t COMET_BLAST = 60;
inline constexpr std::int32_t COMET_SPEED = 16;  // pixels a frame
// It starts this far above the map, and half as far to the side.
inline constexpr std::int32_t COMET_ABOVE = 300;

// The beacon has come to rest: it is gone, and the comet comes.
void call_comet(Projectile& projectile, MatchDelivery& delivery);

// The comet's frame.
[[nodiscard]] DrillStep comet_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
