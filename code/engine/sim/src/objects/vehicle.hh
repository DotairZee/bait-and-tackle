// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's vehicles and mounted guns on the map (state/vehicle.hh): how
// they drive, float, fire, take hits and blow up. Their worm's keys reach them
// through worms/worm_riding.hh.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/vehicles.hh>

#include <cstdint>

namespace wh::sim {

// One of `kind` under `owner` (the projectiles' listener) at (x, y). With
// `parachute` it comes down on one from there; else it is set down on the
// ground below, or on the water.
ObjectId construct_vehicle(MatchState& match, ObjectId owner, VehicleKind kind, math::Fixed x, math::Fixed y,
                           bool parachute);

// It leaves the match without a blast: the Black Hole Grenade swallows it.
void swallow_vehicle(Vehicle& vehicle, MatchDelivery& delivery);

// Its worm's fire key: a shot, or the end of a burst under way.
void fire_vehicle(Vehicle& vehicle, MatchDelivery& delivery);
// Its worm's jump key.
void jump_vehicle(Vehicle& vehicle, MatchDelivery& delivery);

// The world lists `layers` with the vehicles' where the oil drums are among
// them, in a match that has vehicles: what hits a drum hits a vehicle.
[[nodiscard]] inline std::uint32_t with_vehicles(const MatchState& match, std::uint32_t layers) {
    return match.setup.bt.vehicles.any() && (layers & layer_bit(Layer::OIL_DRUMS)) != 0
               ? layers | layer_bit(Layer::VEHICLES)
               : layers;
}

// How far from its middle a vehicle's side is, for the tests that take every
// other entity for as big as a worm; 0 for any other object.
[[nodiscard]] std::int32_t vehicle_half_width(const MatchState& match, ObjectId id);

}  // namespace wh::sim
