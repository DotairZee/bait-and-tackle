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

// A Luzi's bolt is this long, in pixels, and its spark where it bounces shows
// for so many frames.
inline constexpr std::int32_t LUZI_BOLT_LENGTH = 40;
inline constexpr std::int32_t LUZI_SPARK_FRAMES = 12;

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

// A stinger that went off shows it for this long.
inline constexpr std::int32_t STING_FRAMES = 24;

// A ball of the Tasty Worm Lick swells in its last moment.
inline constexpr std::int32_t BALL_SWELLS_MS = 200;

// The one a cord holds this one of a chain to, the Tasty Worm Lick's or the Worm
// Stinger's; NO_OBJECT for the first, and where that one is gone.
[[nodiscard]] ObjectId chain_ahead(const MatchState& match, const ProjectileBlock& block);

// Where Boggy B's sight is, from the point its worm chose, in pixels; and how
// long his grenade takes to land.
inline constexpr std::int32_t BOGGY_FALL_FRAMES = 2 * FRAMES_A_SECOND;
[[nodiscard]] std::int32_t boggy_sway(const ProjectileBlock& block);

// The Winged Monkey lets go of his oil drum over his target after a second, and
// flies off. He holds the drum in front of him, its middle this far above the
// target, and this far below his own and before it, in pixels.
inline constexpr std::int32_t MONKEY_ARRIVES_FRAMES = FRAMES_A_SECOND;
inline constexpr std::int32_t MONKEY_DRUM_LIFT = 70;
inline constexpr std::int32_t MONKEY_DRUM_BELOW = 36;
inline constexpr std::int32_t MONKEY_DRUM_BEFORE = 12;

// The turns a set W1 Rocket still waits.
[[nodiscard]] std::int32_t rocket_turns_left(const MatchState& match, const ProjectileBlock& block);

}  // namespace wh::sim
