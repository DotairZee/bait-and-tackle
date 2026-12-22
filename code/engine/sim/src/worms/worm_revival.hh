// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Lightning Strike raises the dead, never in a WA match: which
// worm lies under each gravestone, and its return.
#pragma once

#include <match/handlers.hh>

#include <cstdint>

namespace wh::sim {

// A worm that died left `gravestone`: in a Bait & Tackle match who it was is
// kept, for a Lightning Strike.
void remember_grave(MatchState& match, const Worm& worm, ObjectId gravestone);

// The worm under the gravestone stands there again with `health`, and the
// gravestone is gone. Nothing happens for a team that has no worm left in
// play, a gravestone without its worm, or one so deep in the land that no
// worm fits over it.
void revive_worm(MatchDelivery& delivery, ObjectId gravestone, std::int32_t health);

}  // namespace wh::sim
