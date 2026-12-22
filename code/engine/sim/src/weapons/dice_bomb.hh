// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Dice Bomb (Worms Battle Islands), never in a WA match: it
// rolls to a stop, shows a face for a moment, and blows up as hard as the face
// says.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t DICE_FACES = 6;
inline constexpr std::int32_t DICE_BLAST_A_SPOT = 12;
inline constexpr std::int32_t DICE_SHOWS_MS = 1500;

// It has come to rest: a match draw turns up a face.
void turn_up_face(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
