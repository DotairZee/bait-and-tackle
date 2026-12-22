// SPDX-License-Identifier: GPL-3.0-or-later
// What Bait & Tackle's weapons that a worm sets down and that stay for turns
// share, never in a WA match: how one stands on the land, tells its team it is
// done with it, and breaks.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// The match's turn count, as the manager keeps it.
[[nodiscard]] std::int32_t turn_number(const MatchState& match);

// No team has its turn: one turn has ended and the next has not started.
[[nodiscard]] bool between_turns(const MatchState& match);

// The turn that runs, or between two turns the one that follows.
[[nodiscard]] std::int32_t coming_turn(const MatchState& match);

// It came to rest and stays as `flight`, its block's dig_time keeping its
// team: its loop in flight stops, and its team hears that its shot is gone, so
// the turn may end.
void stay_as(Projectile& projectile, Flight flight, MatchDelivery& delivery);

// It keeps still while there is land under it, and falls when there is none.
void stand_on_land(const MatchState& match, Projectile& projectile);

// It explodes at its next frame, with its own shot's explosion.
void go_off(Projectile& projectile);

// An explosion's hit on it (message EXPLOSION); its push is undone at its
// next frame while it stands.
[[nodiscard]] std::int32_t blast_on(Projectile& projectile, const Message& message, MatchDelivery& delivery);

}  // namespace wh::sim
