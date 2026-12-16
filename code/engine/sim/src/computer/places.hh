// SPDX-License-Identifier: GPL-3.0-or-later
// How the computer judges the places its search found: what is dangerous
// near them, how near they are to falling into the water, and which of them
// is best to stand at or nearest a crate.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/computer.hh>

#include <cstdint>
#include <optional>
#include <span>

namespace wh::sim {

// What choosing a spot keeps to (pick_spot's flags).
inline constexpr std::uint32_t KEEP_TO_TARGET_SIDE = 1;  // no spot past the target from the worm
inline constexpr std::uint32_t FAR_FROM_TARGET = 2;      // further from the target is better

// Whether anything about to go off is in the world: a worm with no health
// left, a mine set off or arming, or a projectile, apart from its own worm.
[[nodiscard]] bool danger_present(const MatchState& match, ObjectId worm);

// How good the 16.16 point is to stand at: higher than `level` is better,
// as is far from worms (its own team's doubly, those about to blow up
// eightfold), mines, projectiles and oil drums, and from falling into the
// water either way.
[[nodiscard]] std::int32_t place_score(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                       std::int32_t level, std::int32_t x, std::int32_t y);

// How soon a walk from pixel (x, y) the way `direction` goes falls into the
// water: 0x13333 already in it, from 0x13333 down to 0x3333 the sooner the
// walk falls in, 0x3333 when it does not within 256 steps, 0 at a wall.
[[nodiscard]] std::int32_t water_risk(const MatchState& match, std::int32_t x, std::int32_t y, std::int32_t direction);

// The best of the spots, or -1 when there are none; the earlier of equals.
[[nodiscard]] std::int32_t pick_spot(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                     std::span<const ComputerSpot> spots, std::int32_t target_x, std::int32_t target_y,
                                     std::uint32_t flags);

// The 16.16 point dropped to the ground below it, by 8 pixels then by 1,
// to the last place a worm's shape fits with the ground a pixel below, down
// to 64 pixels above the water at most. False, the point perhaps moved,
// when the shape does not fit at the point or no ground is found.
[[nodiscard]] bool drop_to_ground(const MatchState& match, std::uint32_t layers, std::int32_t x, std::int32_t& y);

// How good a high place to teleport to the 16.16 place (x, y) is, for a
// worm at (from_x, from_y): y dropped to the ground first. Nothing when no
// ground is found, the water is near on both sides, a worm, a mine or a
// crate is within 64 pixels, or it is within 256 pixels of the worm, across
// and up added; else the higher and the farther the better, a pixel up
// counting as 40 across. Wrapping, as WA.exe's.
[[nodiscard]] std::optional<std::int32_t> high_place_score(const MatchState& match, std::uint32_t layers,
                                                           std::int32_t from_x, std::int32_t from_y, std::int32_t x,
                                                           std::int32_t& y);

// The spot within 28 pixels of a crate, the nearest to one; nothing when
// none is, or there is no crate.
[[nodiscard]] std::optional<std::int32_t> spot_near_crate(const MatchState& match, const ComputerBlock& block);

// The entity of the layers in the mask nearest the 16.16 point, by the sum
// of its distances along x and along y: that distance, or nothing when no
// entity is in those layers.
[[nodiscard]] std::optional<std::int32_t> nearest_in_layers(const MatchState& match, std::int32_t x, std::int32_t y,
                                                            std::uint32_t layers);

}  // namespace wh::sim
