// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- how well a worm stands as its turn ends: whether the enemy's
// worms see it down a clear line, whether land covers it from above, how
// near the water it is, and how far it has wandered from the fight. Read off
// the landscape's collision mask, one bit a pixel.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/match.hh>

#include <cstdint>

namespace wh::bot {

// An enemy worm nearer than this with a clear line to the worm can shoot it
// straight next turn.
inline constexpr std::int32_t EXPOSED_RANGE = 800;
// What each such enemy worm costs: about a third of a Bazooka's hit on the
// worm, as judge_turn counts the turn's own health.
inline constexpr std::int64_t EXPOSED_VALUE = 150;
// Land this far above the worm keeps off what falls: the strikes, a mortar,
// a grenade lobbed high.
inline constexpr std::int32_t ROOF_HEIGHT = 120;
inline constexpr std::int64_t ROOF_VALUE = 60;
// Nearer the water than this, each pixel costs WATER_POINT: a knock that
// would not hurt much drowns the worm.
inline constexpr std::int32_t WATER_MARGIN = 80;
inline constexpr std::int64_t WATER_POINT = 3;
// Farther than this from the nearest enemy worm, each ten pixels more cost
// a point, so the worm stays within reach of a shot next turn.
inline constexpr std::int32_t FAR_FROM_FIGHT = 900;

// Whether the landscape is solid at `place`; outside the map, it is not.
[[nodiscard]] bool land_at(const sim::MatchState& state, Place place);

// Whether no land lies on the line from `from` to `to`, the few pixels
// around each end left out: a worm stands on land and touches it.
[[nodiscard]] bool clear_between(const sim::MatchState& state, Place from, Place to);

// What the enemy worms that see the worm of `turn` cost it: EXPOSED_VALUE
// each, as position_value() counts them; 0 for a worm dead or gone.
[[nodiscard]] std::int64_t exposure_value(const sim::MatchState& state, Turn turn);

// How well the worm of `turn` stands, as the sum of the costs above: 0 for a
// worm no enemy sees, with no roof, out of the water's reach and near the
// fight. A worm dead or gone counts 0, its loss counted as health.
[[nodiscard]] std::int64_t position_value(const sim::MatchState& state, Turn turn);

}  // namespace wh::bot
