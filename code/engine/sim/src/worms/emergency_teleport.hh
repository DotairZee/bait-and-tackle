// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Emergency Teleport (Worms 2: Armageddon, Worms Reloaded),
// never in a WA match.
#pragma once

#include <match/handlers.hh>

namespace wh::sim {

// Every worm of the worm's team still in play goes to a place of its own that
// has room for one, drawn as a crate's is.
void teleport_team(Worm& worm, MatchDelivery& delivery);

}  // namespace wh::sim
