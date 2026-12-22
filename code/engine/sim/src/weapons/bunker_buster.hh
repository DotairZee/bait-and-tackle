// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Bunker Buster and Super Bunker Buster (Worms 2:
// Armageddon, Worms Reloaded), never in a WA match: called down on a point
// from above, one drills a tunnel straight down through the land and blows up
// at the end of it, or on the worm or oil drum it meets. The Super one can be
// set off as it drills: a blast where it is, then four on each side, each
// farther out.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// It drills for as long as Reloaded's does, 200 of its 60 frames a second,
// at a pixel and a quarter a frame: about 208 pixels of land.
inline constexpr std::int32_t DRILL_FRAMES = 200 * FRAMES_A_SECOND / 60;
inline constexpr std::int32_t DRILL_STEP = math::Fixed::ONE_RAW * 5 / 4;

// The Super Bunker Buster's blasts: four pairs, 53 pixels apart (Reloaded's
// 17 units) and 16 of its frames after one another, each as strong as the
// one in the middle.
inline constexpr std::int32_t SIDE_BLASTS = 4;
inline constexpr std::int32_t SIDE_BLAST_PIXELS = 53;
inline constexpr std::int32_t SIDE_BLAST_FRAMES = 16 * FRAMES_A_SECOND / 60;

// How a frame of it ends.
enum class DrillStep : std::uint8_t {
    GOES_ON,
    EXPLODES,  // where it is
    GONE,      // without a blast
};

// It has touched land: it starts to drill, or drills on.
void start_drilling(Projectile& projectile, MatchDelivery& delivery);

// A frame of it drilling.
[[nodiscard]] DrillStep drill_frame(Projectile& projectile, MatchDelivery& delivery);

// Its worm's fire key while the Super one drills: its blasts start at its
// next frame.
void start_side_blasts(Projectile& projectile, MatchDelivery& delivery);

// A frame of its blasts.
[[nodiscard]] DrillStep side_blast_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
