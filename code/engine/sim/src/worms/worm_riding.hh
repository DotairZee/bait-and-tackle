// SPDX-License-Identifier: GPL-3.0-or-later
// A worm in one of Bait & Tackle's vehicles or at a mounted gun (state
// RIDING): it climbs in and out by a key of its own, its other keys drive the
// vehicle (objects/vehicle.hh), and firing the vehicle's weapon is its shot of
// the turn. Inside a vehicle nothing hits it but what the vehicle passes on; at
// a gun it stands in the open, and a hit throws it off.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/vehicle.hh>
#include <wh/sim/vehicles.hh>

#include <cstdint>

namespace wh::sim {

// Message CLIMB_IN: into the vehicle beside it, or out of the one it is in.
void climb_key(Worm& worm, MatchDelivery& delivery);

// It leaves its vehicle for where it fits nearest its seat. A shot of the
// turn begun and not finished is over.
void climb_out(Worm& worm, MatchDelivery& delivery);
// Its vehicle throws it out, up and away.
void throw_out(Worm& worm, MatchDelivery& delivery);

// set_state enters and leaves state RIDING.
void enter_riding(Worm& worm);
void leave_riding(Worm& worm);

// Its frame's keys go to its vehicle.
void riding_keys(Worm& worm, MatchDelivery& delivery);
void riding_fire_key(Worm& worm, MatchDelivery& delivery);
void riding_jump_key(Worm& worm, MatchDelivery& delivery);

// The vehicle's weapon as the worm's shot of the turn. It starts, at most
// `limit` times a turn, if the worm may fire; one that `runs` on holds the turn
// until it is over, and so does the last. Whether it started.
[[nodiscard]] bool start_mounted_shot(Worm& worm, VehicleKind kind, std::int32_t limit, bool runs,
                                      MatchDelivery& delivery);
// The shot, and with it the worm's attack, is over: the retreat starts.
void end_mounted_shot(Worm& worm, VehicleKind kind, MatchDelivery& delivery);

// The same, for whatever vehicle the worm is in.
void stop_mounted_shot(Worm& worm, MatchDelivery& delivery);

// The most one attack with `kind` does to a worm; 0 for no limit.
[[nodiscard]] std::int32_t mounted_most(VehicleKind kind);
// What a hit does to the worm while an attack with a vehicle is under way,
// which is counted; the hit itself at any other time.
[[nodiscard]] std::int32_t mounted_hit(MatchState& match, const WormBlock& block, std::int32_t hit);
// The turn is over, and the attack with it.
void forget_mounted_hits(MatchState& match);

}  // namespace wh::sim
