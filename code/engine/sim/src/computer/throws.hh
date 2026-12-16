// SPDX-License-Identifier: GPL-3.0-or-later
// How the computer judges a blast and a throw: the damage a blast would do
// to enemies and to its own side, and the arc a launched or thrown shot
// would fly to reach a point.
#pragma once

#include <computer/plans.hh>
#include <match/handlers.hh>

#include <wh/sim/state/computer.hh>
#include <wh/sim/state/landscape.hh>

#include <cstdint>
#include <optional>

namespace wh::sim {

// The damage a blast of `radius` pixels and `damage` at the 16.16 point
// would do to the worms: what enemies would lose, more for the worm that
// last hurt the computer's and for a team after a player's team, and what
// its own side would, allies thrice and spared teams fivefold, weighed by
// its skill. A worm near the water counts up to twice. Its own worm
// is left out if `skip_own`.
[[nodiscard]] PlanDamage blast_damage(const MatchState& match, const ComputerBlock& block, ObjectId worm, bool skip_own,
                                      std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t damage);

// A thrown shot's aim: where it starts and is to land, what pulls it each
// frame, in how many frames it is to land, and its blast.
struct ThrowAim {
    std::int32_t from_x;
    std::int32_t from_y;
    std::int32_t at_x;
    std::int32_t at_y;
    std::int32_t pull_x;  // wind
    std::int32_t pull_y;  // gravity
    std::int32_t frames;
    std::int32_t radius;
    std::int32_t damage;
    bool lands_anywhere;  // a shot that hits nothing in its frames still counts
};

// The plan for throwing the weapon so: the launch the worm's keys can make
// toward that point, flown against the picture frame by frame. Nothing
// when the power is below 0x1999, the shot meets the map's roof or a
// closed border, or it hits nothing when it must.
[[nodiscard]] std::optional<ComputerPlan> plan_throw(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                                     const CollisionMask& picture, Weapon weapon, const ThrowAim& aim);

}  // namespace wh::sim
