// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's E.M.P. Grenade (Worms Battle Islands), never in a WA match: its
// pulse hurts nobody, but puts out the mines, Sentry Guns and Electromagnets in
// its reach for good, unless lightning wakes a gun or a magnet again.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t EMP_REACH = 42;  // pixels

void send_pulse(MatchDelivery& delivery, math::Fixed x, math::Fixed y, std::int32_t reach);

// A frame of what it put out. False once it has sunk.
[[nodiscard]] bool dead_frame(Projectile& projectile, MatchDelivery& delivery);

// Harm to it, which it still takes: with its health gone it blows up.
void harm_dead(Projectile& projectile, std::int32_t harm);

// Lightning wakes it.
void wake_up(Projectile& projectile);

}  // namespace wh::sim
