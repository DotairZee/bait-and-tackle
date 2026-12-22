// SPDX-License-Identifier: GPL-3.0-or-later
// What Bait & Tackle's weapons find in the match: the worms they may touch,
// those not on their way out, and the shots that stand.
#pragma once

#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <vector>

namespace wh::sim {

// Whether the worm is still in play: placed, and not falling off the map,
// drowning or dead.
[[nodiscard]] bool in_play(const Worm& worm);

// Every worm in play, as the match lists its objects.
[[nodiscard]] std::vector<ObjectId> worms_in_play(const MatchState& match);

// Whether the shot is where a worm in play stands, any but the one that fired
// it.
[[nodiscard]] bool touches_worm(const MatchState& match, const Projectile& shot);

// Every shot that flies or stands that way, as the match lists its objects.
[[nodiscard]] std::vector<const Projectile*> shots_that(const MatchState& match, Flight flight);

}  // namespace wh::sim
