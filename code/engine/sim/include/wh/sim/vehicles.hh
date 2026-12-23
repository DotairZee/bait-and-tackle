// SPDX-License-Identifier: GPL-3.0-or-later
// What can be asked of a match about its vehicles and mounted guns: where they
// aim and seat their worm, whose they are, and which one a worm could take.
#pragma once

#include <wh/math/fixed.hh>
#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/state/worm.hh>

#include <cstdint>

namespace wh::sim {

// The unit vector (16.16) its gun or drill points along.
struct VehicleAim {
    math::Fixed dx;
    math::Fixed dy;
};

[[nodiscard]] VehicleAim vehicle_aim(const VehicleBlock& block);

// A place on the map.
struct VehiclePoint {
    math::Fixed x;
    math::Fixed y;
};

// Where the point so many pixels from the middle of one that is upright and
// faces right is, as it stands with its middle at `middle` and leans.
[[nodiscard]] VehiclePoint vehicle_point(const VehicleBlock& block, const VehiclePoint& middle, std::int32_t across,
                                         std::int32_t down);

// Where its worm's middle is, in its seat or at its gun.
[[nodiscard]] VehiclePoint vehicle_seat(const Vehicle& vehicle);
// Where its gun or its drill turns.
[[nodiscard]] VehiclePoint vehicle_gun(const Vehicle& vehicle);

// The vehicle the worm is in, or no object.
[[nodiscard]] ObjectId vehicle_of(const MatchState& match, const Worm& worm);
// The one the worm could climb into from where it is, or none: the nearest of
// those it faces, else of those behind it. Another worm in it is thrown out.
[[nodiscard]] ObjectId vehicle_in_reach(const MatchState& match, const Worm& worm);
// Whether it may climb in now: its turn, on its feet and with no weapon out.
[[nodiscard]] bool may_climb_in(const MatchState& match, const Worm& worm);

// While a Dubstep Gun plays every worm and vehicle on the map dances: how many
// pixels off the ground they are, 0 while none plays (drawing).
[[nodiscard]] std::int32_t dance_hop(const MatchState& match);

// Its worm, or none.
[[nodiscard]] const Worm* worm_in(const MatchState& match, const VehicleBlock& block);

}  // namespace wh::sim
