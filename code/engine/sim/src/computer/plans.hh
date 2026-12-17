// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's shot plans: what a plan of each kind holds, how two plans
// are compared, and how a launch speed becomes the aim and power the worm
// can set.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/computer.hh>
#include <wh/sim/state/weapon_def.hh>

#include <cstddef>
#include <cstdint>

namespace wh::sim {

// What a plan is (its word PLAN_KIND).
enum class PlanKind : std::int32_t {
    NONE = 0,
    PLACED = 1,     // set down beside a worm: Dynamite, the Mine, the Sheep
    LINE = 2,       // a straight shot: the guns
    THROWN = 3,     // a launched or thrown shot along its arc
    TARGETED = 4,   // a strike at a point
    CLOSE = 5,      // close combat: a push
};

// The plan's words every kind fills.
inline constexpr std::size_t PLAN_WEAPON_DEF = 2;  // the weapon again, where WA.exe keeps its definition's address
inline constexpr std::size_t PLAN_ENEMY_DAMAGE = 3;
inline constexpr std::size_t PLAN_OWN_DAMAGE = 4;
inline constexpr std::size_t PLAN_SIZE = 7;  // the blast's radius in pixels; kinds 1 and 4 score by it

// A thrown plan's words.
inline constexpr std::size_t THROW_DAMAGE = 8;
inline constexpr std::size_t THROW_STEPS = 9;     // the frames it was aimed to fly
inline constexpr std::size_t THROW_FLOWN = 10;    // the frames it flew: its fuse (PLAN_FUSE_FRAMES)
inline constexpr std::size_t THROW_FROM_X = 11;   // where it leaves the worm, 16.16
inline constexpr std::size_t THROW_FROM_Y = 12;
inline constexpr std::size_t THROW_AT_X = 13;     // where it was aimed
inline constexpr std::size_t THROW_AT_Y = 14;
inline constexpr std::size_t THROW_HIT_X = 15;    // where it stopped, whole pixels in 16.16
inline constexpr std::size_t THROW_HIT_Y = 16;
inline constexpr std::size_t THROW_SPEED_X = 17;  // its launch speed, per frame
inline constexpr std::size_t THROW_SPEED_Y = 18;
inline constexpr std::size_t THROW_DRIFT = 21;    // how far its arc strayed from the straight line
inline constexpr std::size_t THROW_SPOT = 23;     // the spot it is thrown from, -1 for where the worm is

// A straight shot's words.
inline constexpr std::size_t LINE_DAMAGE = 8;
inline constexpr std::size_t LINE_LENGTH = 9;   // how far it went, 16.16 pixels
inline constexpr std::size_t LINE_FROM_X = 10;  // where it starts, 16.16
inline constexpr std::size_t LINE_FROM_Y = 11;
inline constexpr std::size_t LINE_AT_X = 12;    // where it was aimed
inline constexpr std::size_t LINE_AT_Y = 13;
inline constexpr std::size_t LINE_HIT_X = 14;   // where it stopped, whole pixels in 16.16
inline constexpr std::size_t LINE_HIT_Y = 15;
inline constexpr std::size_t LINE_ANGLE = 16;   // the aim: 0 down, 0x8000 level, 0x10000 up
inline constexpr std::size_t LINE_FACING = 17;  // -1 left, 1 right
inline constexpr std::size_t LINE_SPOT = 18;    // the spot it is shot from, -1 for none

// A placed weapon's words: where it is set down, twice, and the spot and
// the place on the route the worm runs to.
inline constexpr std::size_t PLACED_DAMAGE = 8;
inline constexpr std::size_t PLACED_AT_X = 9;     // where it goes off, 16.16
inline constexpr std::size_t PLACED_AT_Y = 10;
inline constexpr std::size_t PLACED_FROM_X = 11;  // where the run away is measured from
inline constexpr std::size_t PLACED_FROM_Y = 12;
inline constexpr std::size_t PLACED_FACING = 13;  // -1 left, 1 right: toward the enemy
inline constexpr std::size_t PLACED_SPOT = 14;    // the spot it is set down at, -1 for none
inline constexpr std::size_t PLACED_ROUTE = 15;   // the place on the route run to, -1 for none

// A strike's words: the spot the worm calls it in from, the enemy, where
// the drops first meet the landscape, and where the plane starts its run.
inline constexpr std::size_t TARGETED_DAMAGE = 8;
inline constexpr std::size_t TARGETED_FROM_X = 9;  // the spot, 16.16
inline constexpr std::size_t TARGETED_FROM_Y = 10;
inline constexpr std::size_t TARGETED_AT_X = 11;  // the enemy, 16.16
inline constexpr std::size_t TARGETED_AT_Y = 12;
inline constexpr std::size_t TARGETED_HIT_X = 13;  // where the drops meet the landscape, whole pixels as 16.16
inline constexpr std::size_t TARGETED_HIT_Y = 14;
inline constexpr std::size_t TARGETED_RELEASE_X = 15;  // where the drops' line starts above the map, 16.16
inline constexpr std::size_t TARGETED_AIM_Y = 16;      // the enemy's y once more
inline constexpr std::size_t TARGETED_DIRECTION = 17;  // the way the plane flies: -1 or 1
inline constexpr std::size_t TARGETED_SPOT = 18;       // the spot it is called in from, -1 for none

// A close-combat blow's words: the box it reaches, in pixels from the
// worm, and where the worm stands.
inline constexpr std::size_t CLOSE_LEFT = 7;
inline constexpr std::size_t CLOSE_TOP = 8;
inline constexpr std::size_t CLOSE_RIGHT = 9;
inline constexpr std::size_t CLOSE_BOTTOM = 10;  // always 15
inline constexpr std::size_t CLOSE_X = 12;       // 16.16
inline constexpr std::size_t CLOSE_Y = 13;
inline constexpr std::size_t CLOSE_FACING_WAY = 14;  // -1 left, 1 right
inline constexpr std::size_t CLOSE_SPOT = 15;    // the spot it is struck from, -1 for none

// The aim and power the worm can set for a launch speed, the speed they
// give, and where the shot leaves the worm.
struct Launch {
    std::int32_t x;
    std::int32_t y;
    std::int32_t speed_x;
    std::int32_t speed_y;
    std::int32_t power;   // 16.16 up to 1.0, a multiple of 0x369
    std::int32_t angle;   // 0 down, 0x8000 level, 0x10000 up, a multiple of 0x200
    std::int32_t facing;  // -1 left, 1 right
};

// The launch for a speed per frame from (x, y): the power and the angle as
// the worm's keys step them, and the speed they give. The launchers' shots
// start 14 pixels out along the aim.
[[nodiscard]] Launch quantize_launch(const MatchState& match, const WeaponDef& weapon, std::int32_t x, std::int32_t y,
                                     std::int32_t speed_x, std::int32_t speed_y);

// Whether plan `b` is at least as good as plan `a`: one that hurts no ally
// beats one that does, one that hurts an enemy beats one that does not,
// then each kind's score.
[[nodiscard]] bool plan_at_least_as_good(MatchState& match, const ComputerBlock& block, const ComputerPlan& a,
                                         const ComputerPlan& b);

// The plan's damage to enemies and to its own side, the enemies' share
// lessened by how far or how long the shot goes for kinds 2 to 4.
struct PlanDamage {
    std::int32_t enemy;
    std::int32_t own;
};

[[nodiscard]] PlanDamage weighed_damage(const MatchState& match, const ComputerPlan& plan);

}  // namespace wh::sim
