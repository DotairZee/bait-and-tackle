// SPDX-License-Identifier: GPL-3.0-or-later
// Where Bait & Tackle's shots that act on their own are in what they do, as
// their blocks keep it, for the simulation and for whatever draws them.
#pragma once

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// How long a beam is shown (Flight::SHOWN): a third of a second.
inline constexpr std::int32_t SHOWN_FRAMES = 16;
// The frame it is at; below 0 it still waits to be shown.
[[nodiscard]] std::int32_t shown_age(const ProjectileBlock& block);
// The E.M.P. Grenade's pulse is shown for longer: half a second.
inline constexpr std::int32_t PULSE_FRAMES = 26;
// The Knock-Out's star and the Gravedigger's dirt.
inline constexpr std::int32_t STAR_FRAMES = 18;
inline constexpr std::int32_t DIRT_FRAMES = 24;

// The bolts of a Luzi's bullet are so long and go so far a frame, in pixels: one
// for each part of its way, each after the one before.
inline constexpr std::int32_t LUZI_BOLT_LENGTH = 40;
inline constexpr std::int32_t LUZI_BOLT_SPEED = 24;

// The OMG Strike's satellite is in its place, has charged, has fired and is
// gone after so many frames.
inline constexpr std::int32_t LASER_ARRIVED = 35;
inline constexpr std::int32_t LASER_CHARGED = LASER_ARRIVED + 60;
inline constexpr std::int32_t LASER_FIRED = LASER_CHARGED + FRAMES_A_SECOND;
inline constexpr std::int32_t LASER_GONE = LASER_FIRED + 45;
// It is this far above the map, in pixels. Its beam leans 30 degrees from
// straight down, and is a cone that spreads 9.2 degrees to each side: how far
// across its edges and its middle go for each pixel down, in 65536ths.
inline constexpr std::int32_t LASER_ABOVE = 110;
inline constexpr std::int32_t LASER_NEAR_SLOPE = 24842;
inline constexpr std::int32_t LASER_MIDDLE_SLOPE = 37837;
inline constexpr std::int32_t LASER_FAR_SLOPE = 53530;
// How far across it has gone, that far below the satellite.
[[nodiscard]] std::int32_t laser_across(std::int32_t slope, std::int32_t below);

// A stinger that stung shows it for this long.
inline constexpr std::int32_t STING_FRAMES = 16;

// A blob the Tasty Worm Lick left bursts in its last moment.
inline constexpr std::int32_t BLOB_BURSTS_MS = 120;

// How far the Tasty Worm Lick's tongue or the Worm Stinger's tail is out, in
// 256ths of its reach.
inline constexpr std::int32_t LASH_WHOLE = 256;
[[nodiscard]] std::int32_t lash_out(const ProjectileBlock& block);

// Whether it is the Worm Stinger's tail.
[[nodiscard]] bool is_tail(const ProjectileBlock& block);

// Where Boggy B's sight is, from the point its worm chose, in pixels; and how
// long his grenade takes to land.
inline constexpr std::int32_t BOGGY_FALL_FRAMES = 2 * FRAMES_A_SECOND;
[[nodiscard]] std::int32_t boggy_sway(const ProjectileBlock& block);

// The Winged Monkey lets go of his oil drum over his target after a second, and
// flies off. The drum hangs under him, its middle this far above the target
// and this far below him, in pixels.
inline constexpr std::int32_t MONKEY_ARRIVES_FRAMES = FRAMES_A_SECOND;
inline constexpr std::int32_t MONKEY_DRUM_LIFT = 70;
inline constexpr std::int32_t MONKEY_DRUM_BELOW = 38;

// The turns a set W1 Rocket still waits.
[[nodiscard]] std::int32_t rocket_turns_left(const MatchState& match, const ProjectileBlock& block);

}  // namespace wh::sim
