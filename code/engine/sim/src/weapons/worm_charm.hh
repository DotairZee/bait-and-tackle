// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Worm Charm (Worms Clan Wars), never in a WA match: set down
// lucky or unlucky, it gives every worm near it a point of health each turn or
// takes one, and makes the blows of a worm near it harder or softer.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t CHARM_REACH = 100;  // pixels
inline constexpr std::int32_t CHARM_HEALTH = 1;
inline constexpr std::int32_t CHARM_MOST_HEALTH = 200;
inline constexpr std::int32_t CHARM_DAMAGE = 5;
inline constexpr std::int32_t CHARM_STRENGTH = 50;  // the harm that breaks it

// It has come to rest: its worm's bounce setting, high for bad luck, chose its
// luck.
void hang_charm(Projectile& projectile, MatchDelivery& delivery);

// Its frame. False once it has sunk.
[[nodiscard]] bool charm_frame(Projectile& projectile, MatchDelivery& delivery);

// `hit`, a worm's harm, with the luck of the worm whose turn it is: a harm
// never falls below 1.
[[nodiscard]] std::int32_t charmed_hit(const MatchState& match, std::int32_t hit);

}  // namespace wh::sim
