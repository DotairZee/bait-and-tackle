// SPDX-License-Identifier: GPL-3.0-or-later
// Which of Bait & Tackle's vehicles and mounted guns a match has, and where
// they come from: set down on the map at its start, and dropped from the sky.
#pragma once

#include <match/handlers.hh>

#include <cstdint>
#include <vector>

namespace wh::sim {

// The vehicles set down at the start, at spawn keys (x << 16 | y): as many
// vehicles as `keys` has, but for the last `guns` of them, which are guns.
void set_down_vehicles(MatchState& match, const std::vector<std::int32_t>& keys, std::int32_t guns);

// Between two turns: whether one of the match's kinds, drawn, came down on a
// parachute. Its chance is the match's own.
[[nodiscard]] bool drop_vehicle(MatchDelivery& delivery);

}  // namespace wh::sim
