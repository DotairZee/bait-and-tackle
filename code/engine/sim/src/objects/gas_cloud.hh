// SPDX-License-Identifier: GPL-3.0-or-later
// Gas clouds (the scatter effect, class tag 25): given off by walking shots,
// they drift, rise and swell, poisoning the worms near them every eleventh
// frame until they fade.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>

#include <cstdint>

namespace wh::sim {

// A cloud under `owner` at (x, y) of poison
// `strength` for `team`; how fast it fades takes a draw from the match's
// generator.
ObjectId construct_gas_cloud(MatchState& match, ObjectId owner, math::Fixed x, math::Fixed y, std::int32_t strength,
                             std::int32_t team);

// Every worm standing, moving, jumping or swinging within `reach` of (x, y),
// counted in whole pixels across plus down, takes the poison.
void poison_near(MatchDelivery& delivery, math::Fixed x, math::Fixed y, std::int32_t reach, std::int32_t amount,
                 std::int32_t team);

// A cloud let out by one of Bait & Tackle's weapons: under the shots'
// launcher, and with a speed of its own to start with. It lasts two and a half
// to three seconds, where WA's lasts one.
void release_gas_cloud(MatchDelivery& delivery, math::Fixed x, math::Fixed y, math::Fixed speed_x, math::Fixed speed_y,
                       std::int32_t strength, std::int32_t team);

}  // namespace wh::sim
