// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Sheep on a Rope (Worms Reloaded and others), never in a WA
// match: it walks and jumps as the Sheep does. Its worm's fire key throws a rope
// up ahead of it, the turn keys swing it, the fire key lets go and, in the air,
// throws the rope again. With no throw left the fire key blows it up.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t ROPE_SHEEP_THROWS = 5;
inline constexpr std::int32_t ROPE_SHEEP_BLAST = 65;
inline constexpr std::int32_t ROPE_SHEEP_RUNS_MS = 20000;
inline constexpr std::int32_t ROPE_SHEEP_REACH = 250;  // pixels

// Whether the shot is the sheep, which starts out with all its throws.
[[nodiscard]] bool throws_ropes(const ShotConfig& shot);

// On its rope.
[[nodiscard]] bool hangs(const Projectile& projectile);

// Its worm's fire key. False when it blows up for it.
[[nodiscard]] bool rope_sheep_key(Projectile& projectile, MatchDelivery& delivery);

// Its frame in the air, besides its flight: back on the land it walks on.
void rope_sheep_frame(Projectile& projectile, MatchDelivery& delivery);

// The turn keys, 1 to the right and -1 to the left.
void swing_rope_sheep(Projectile& projectile, std::int32_t way, MatchDelivery& delivery);

}  // namespace wh::sim
