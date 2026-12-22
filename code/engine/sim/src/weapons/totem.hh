// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Worship (Worms 2: Armageddon, Worms Reloaded), never in a WA
// match: a totem its worm sets down. Between turns, while more totems of a
// side stand than of its enemies, that side's worms gain a little health and
// the others lose as much. Any harm breaks it.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// Reloaded's: 2 health a turn, up to 250; what it takes leaves a worm 1.
inline constexpr std::int32_t TOTEM_HEALTH = 2;
inline constexpr std::int32_t TOTEM_MOST_HEALTH = 250;

// It has come to rest: it stands for its team (TOTEM_STANDING), its block's
// heading keeping the turn it last worked for.
void raise_totem(Projectile& projectile, MatchDelivery& delivery);

// A frame of the standing totem. False once it has sunk: the caller destroys
// it without a blast.
[[nodiscard]] bool totem_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
