// SPDX-License-Identifier: GPL-3.0-or-later
// The Luzi's bullets (Worms W.M.D's version of the Uzi), never in a WA match.
// A bullet flies straight, bounces off the land it meets and flies on, up to
// ten times, until it meets a worm, or anything else a bullet hits. It does
// that a little harm, pushes nothing and leaves the land as it was.
#pragma once

#include <match/handlers.hh>
#include <weapons/weapon_settings.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t LUZI_BOUNCES = 10;

// One bullet along `shot`'s speed, a pixel a step, for no longer in all than
// the gun's range.
void fire_ricochet(MatchDelivery& delivery, const GunSettings& gun, const LaunchParams& shot);

}  // namespace wh::sim
