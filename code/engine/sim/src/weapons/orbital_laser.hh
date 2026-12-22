// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's OMG Strike (Worms W.M.D), never in a WA match: a satellite
// that comes in over the map, behind the point its worm chose, and charges. Its
// beam is a cone that leans the way the strike was called and goes through the
// whole map: at its end it does 80 damage to every worm in it, sets off the
// mines and oil drums, breaks the crates, and burns the land away. Whatever
// stands right behind something else, seen from the satellite, is spared, and
// so is the land in that shadow.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t LASER_DAMAGE = 80;

// Its frame. False once the satellite has gone: the caller destroys it without
// a blast.
[[nodiscard]] bool laser_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
