// SPDX-License-Identifier: GPL-3.0-or-later
// The parts of the computer's shot search that are not frames: a weapon
// list's draw, the weighing of a plan's harm to its own side, and the throw
// search's set-up and test of a throw. The frames' steps are in thinking.hh.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/computer.hh>
#include <wh/sim/state/computer_thinking.hh>
#include <wh/sim/state/weapon_def.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace wh::sim {

// The weapons of `list` the team can use now, in its order, each weighed by
// its count (1 more than it, at most 21; any number counts as 20 more) times
// the computer's preference for it. Weights of 0 or less are left out.
void gather_weapons(std::vector<WeaponDraw>& draws, const MatchState& match, std::int32_t team,
                    std::span<const Weapon> list);

// The weighted draw from a draw's low 16 bits: the first weapon whose
// share of the weights so far, out of 0x10000, is above them. The shares are
// a 32-bit multiply that wraps, so a list whose weights add up too high may
// give nothing.
[[nodiscard]] std::optional<std::int32_t> draw_weapon(const std::vector<WeaponDraw>& draws, std::uint32_t draw);

// Cuts the plan's harm to its own side by the computer's skill and level,
// and gives whether the plan stands: it does while that harm is 0 or small
// beside the enemies' harm, the more so the fewer worms the team has left.
// A plan that does not stand loses its kind.
[[nodiscard]] bool own_harm_allowed(const ComputerBlock& block, ComputerPlan& plan);

// The next enemy worm in the world's list from slot `from` on: a worm of
// another team standing among the worms. -1 when there is none.
[[nodiscard]] std::int32_t next_enemy(const MatchState& match, std::int32_t team, std::size_t from);

// The aim the worm can set along (x, y): its angle, 0 down to 0x10000 up in
// the worm's steps of 0x200, and the way it faces. Turns (x, y) into the unit
// vector of that aim.
struct LineAim {
    std::int32_t angle;
    std::int32_t facing;  // -1 left, 1 right

    friend bool operator==(const LineAim&, const LineAim&) = default;
};

[[nodiscard]] LineAim aim_along(const MatchState& match, math::Fixed& x, math::Fixed& y);

// Where a gun's shot from (from_x, from_y) at (to_x, to_y), all 16.16, stops
// in the search's picture, and its plan: the shot goes along the aim the
// worm can set, a pixel at a time up to the gun's range, until the picture
// is solid within 3 pixels of it. Nothing for a shot that leaves the map,
// one stopped where it starts, or a gun with no range.
struct LineShot {
    std::int32_t from_x;
    std::int32_t from_y;
    std::int32_t to_x;
    std::int32_t to_y;
    std::int32_t radius;  // the blast counted where it stops
    std::int32_t damage;
};

[[nodiscard]] std::optional<ComputerPlan> plan_line(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                                    const CollisionMask& picture, Weapon weapon, const LineShot& shot);

// A placed weapon set down at the spot (from_x, from_y) for the enemy at
// (at_x, at_y), all 16.16, with a blast of `size` pixels and `damage`:
// nothing when the spot is more than 8 pixels below the enemy or more than
// 20 from it, across and up added. The worm faces the enemy; its own
// worm's harm is not counted.
struct PlacedAim {
    std::int32_t from_x;
    std::int32_t from_y;
    std::int32_t at_x;
    std::int32_t at_y;
    std::int32_t size;
    std::int32_t damage;
};

[[nodiscard]] std::optional<ComputerPlan> placed_plan(const MatchState& match, const ComputerBlock& block,
                                                      ObjectId worm, Weapon weapon, const PlacedAim& aim);

// The placed search's frame for a weapon, its plan's kind cleared first.
[[nodiscard]] PlacedSearchFrame placed_search(Computer& computer, Weapon weapon, PlanInto into);

// A strike called in from the spot (from_x, from_y) on the enemy at
// (at_x, at_y), all 16.16, the plane flying `direction` (-1 or 1); the
// drops' blast is `size` pixels across with `damage`, and the wind takes
// them `slope` across a pixel down.
struct StrikeAim {
    std::int32_t from_x;
    std::int32_t from_y;
    std::int32_t at_x;
    std::int32_t at_y;
    std::int32_t slope;
    std::int32_t size;
    std::int32_t damage;
    std::int32_t direction;
};

// The strike's plan: the line its drops fall along, from 208 pixels above
// the map down to the enemy, followed a pixel at a time to where the
// picture is first solid. Nothing when the line reaches the water first, or
// where WA.exe never ends (an unported note).
[[nodiscard]] std::optional<ComputerPlan> strike_plan(MatchState& match, const ComputerBlock& block, ObjectId worm,
                                                      const CollisionMask& picture, Weapon weapon,
                                                      const StrikeAim& aim);

// The strike search's frame for a weapon, its plan's kind cleared first.
[[nodiscard]] StrikeSearchFrame strike_search(Computer& computer, Weapon weapon, PlanInto into);

// A close-combat blow's plan from the 16.16 point, facing -1 left or 1
// right: the box it reaches and the damage to the worms in it.
[[nodiscard]] ComputerPlan close_plan(const MatchState& match, const ComputerBlock& block, ObjectId worm, Weapon weapon,
                                      std::int32_t x, std::int32_t y, std::int32_t top, std::int32_t damage,
                                      std::int32_t facing);

// The close-combat search's frame for a weapon, its plan's kind cleared
// first. WA.exe plans the Fire Punch alone; the others find nothing.
[[nodiscard]] CloseSearchFrame close_search(Computer& computer, Weapon weapon, PlanInto into);

// The line search's frame for a gun, its plan's kind cleared first.
[[nodiscard]] LineSearchFrame line_search(Computer& computer, Weapon weapon, PlanInto into);

// The throw search's frame for a thrown or launched weapon, its plan's kind
// cleared first: a fused weapon's throws timed to land as its fuse runs
// out, 1 to 5 seconds; one that explodes on what it hits, flights of 0.1 to
// 3 seconds; any other, its own fuse alone.
[[nodiscard]] ThrowSearchFrame throw_search(const MatchState& match, Computer& computer, Weapon weapon, PlanInto into);

// Whether the search takes a throw's plan, made for `time` (16.16 seconds)
// from the spot at pixel (spot_x, spot_y): a fused throw must land within
// 0.3 seconds of its fuse, every throw within 32 pixels of its aim unless
// the weapon lets it miss, and fire no higher above the spot than it is to
// the side, nor more than 8 pixels below its aim.
[[nodiscard]] bool throw_kept(const ThrowSearchFrame& frame, const WeaponDef& weapon, const ComputerPlan& plan,
                              std::int32_t time, std::int32_t spot_x, std::int32_t spot_y);

}  // namespace wh::sim
