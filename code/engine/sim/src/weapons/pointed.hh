// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons that act on what the cursor points at, never in a WA
// match: Marked for Death, Steal and the Lightning Strike (Worms 2:
// Armageddon, Worms Reloaded). Each is called down as an air strike of one
// drop, which acts at its target at once and is gone.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// The cursor picks the nearest thing whose middle is this many pixels away or
// less.
inline constexpr std::int32_t POINTED_REACH = 24;

// Reloaded's: a living worm gains 30 health and is cured, a dead one rises
// from its grave with 30, and a crate or an oil drum takes 100 damage.
inline constexpr std::int32_t LIGHTNING_HEALTH = 30;
inline constexpr std::int32_t LIGHTNING_DAMAGE = 100;
// The bolt stands for half a second, and strikes in its fifth frame.
inline constexpr std::int32_t LIGHTNING_FRAMES = FRAMES_A_SECOND / 2;
inline constexpr std::int32_t LIGHTNING_STRIKES_IN = 5;

// A marked worm's next attack does twice the harm.
inline constexpr std::int32_t MARKED_TIMES = 2;

// Whether the worm of `team` may use a weapon with this flight at the target:
// a mark and a theft need an enemy worm there, and a theft something to take; a
// Teleswap needs another worm of its own team and a Teleshield any of them; and
// the Winged Monkey needs room for an oil drum.
[[nodiscard]] bool pointed_target_fits(const MatchState& match, Flight flight, std::uint32_t team, math::Fixed x,
                                       math::Fixed y);

// Whether the worm's weapon is one of them and its cursor's target does not
// fit it, so its fire key does nothing.
[[nodiscard]] bool points_at_nothing(const MatchState& match, const WeaponDef& weapon, const WormBlock& worm);

// The harm a hit of `hit` does the worm: twice as much from its first in a turn
// after the one it was marked in, to the end of that turn.
[[nodiscard]] std::int32_t marked_hit(MatchState& match, const WormBlock& worm, std::int32_t hit);

// Whether the worm is in a Teleshield, which keeps all harm but the water's from
// it until its own next turn starts.
[[nodiscard]] bool shielded(const MatchState& match, const WormBlock& worm);
void drop_shield(MatchState& match, const WormBlock& worm);

// Each shot's frame. False once it is over.
[[nodiscard]] bool swap_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool shield_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool mark_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool steal_frame(Projectile& projectile, MatchDelivery& delivery);
[[nodiscard]] bool lightning_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
