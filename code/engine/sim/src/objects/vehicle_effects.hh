// SPDX-License-Identifier: GPL-3.0-or-later
// What a vehicle leaves in the air: its exhaust, the dust under it, the smoke
// of a damaged one, sparks and spent cases. Only a frontend keeps them, with
// the puffs a worm or a fire makes.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/vehicle.hh>

namespace wh::sim {

// A frame's: exhaust while its engine runs, dust as it rolls and smoke once it
// has lost half its health.
void puff(Vehicle& vehicle, bool engine_runs, bool grounded, MatchDelivery& delivery);
// It came down hard, or leaves the ground.
void kick_up_dust(const Vehicle& vehicle, MatchDelivery& delivery);
// The Helicopter scrapes along land on its side `way`, -1 left, 1 right.
void throw_sparks(const Vehicle& vehicle, std::int32_t way, MatchDelivery& delivery);
// A machine gun's spent case.
void eject_case(const Vehicle& vehicle, MatchDelivery& delivery);

}  // namespace wh::sim
