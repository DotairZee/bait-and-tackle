// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- Bait & Tackle's vehicles and mounted guns: the plans that climb
// into one the worm can reach and use it against each enemy worm near, and
// what the hands press to drive one somewhere (Do::DRIVE).
#pragma once

#include <wh/bot/item_plans.hh>
#include <wh/bot/plan.hh>
#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/state/worm.hh>

#include <cstdint>
#include <vector>

namespace wh::bot {

// A plan that uses a vehicle or a mounted gun, and what it fires.
struct VehiclePlan {
    Plan plan;
    Weapon weapon = Weapon::NONE;
    // SHOT for the shells of the Tank and the Mortar, which are aimed on
    // flights; IN_PLACE for the rest.
    Use use = Use::IN_PLACE;
};

// The vehicle the worm of `turn` is in, or none.
[[nodiscard]] const sim::Vehicle* vehicle_ridden(const sim::MatchState& state, Turn turn);

// The vehicle the worm of `turn` could climb into where it stands; no object
// with none, or with one a worm of its own side sits in.
[[nodiscard]] sim::ObjectId vehicle_to_take(const sim::MatchState& state, Turn turn);

// Where the vehicles and mounted guns nobody sits in are.
[[nodiscard]] std::vector<Place> free_vehicles(const sim::MatchState& state);

// The plans for the vehicle in reach of the worm of `turn`, climbing in
// first, or for the one it is in: for each of the nearest enemy worms, both
// ways where it can come at it from either side.
[[nodiscard]] std::vector<VehiclePlan> vehicle_plans(const sim::MatchState& state, Turn turn);

// What to press this frame to bring `vehicle` to `place`: the arrows, as
// ARROW_LEFT..., none across once it is within `within` pixels.
[[nodiscard]] std::int32_t arrows_to(const sim::MatchState& state, const sim::Vehicle& vehicle, Place place,
                                     std::int32_t within);

// Whether `vehicle` is at `place` as near as `within` pixels, and slow enough
// to stay there. One that drives is never asked for a height.
[[nodiscard]] bool arrived(const sim::Vehicle& vehicle, Place place, std::int32_t within);

}  // namespace wh::bot
