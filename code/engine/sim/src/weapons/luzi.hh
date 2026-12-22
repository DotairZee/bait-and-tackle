// SPDX-License-Identifier: GPL-3.0-or-later
// The Luzi's bolts (Worms W.M.D's version of the Uzi), never in a WA match. A
// bolt of light flies dead straight, bounces off the land it meets up to ten
// times, and goes through whatever else it meets. It does each worm a little
// harm on its way, once; it pushes nothing and leaves the land as it was.
#pragma once

#include <match/handlers.hh>
#include <weapons/weapon_settings.hh>

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstddef>
#include <cstdint>

namespace wh::sim {

// What a bolt carries in place of fragments: its harm.
namespace luzi_fragment {
inline constexpr std::size_t DAMAGE = 2;
}  // namespace luzi_fragment

inline constexpr std::int32_t LUZI_BOUNCES = 10;
inline constexpr std::int32_t LUZI_SPEED = 20;  // pixels a frame
inline constexpr std::int32_t LUZI_FRAMES = 10 * FRAMES_A_SECOND;

// One bolt let go along `shot`'s speed, a pixel long.
void fire_luzi(MatchDelivery& delivery, const GunSettings& gun, const LaunchParams& shot);

// Its frame. False once it is spent, or off the map.
[[nodiscard]] bool luzi_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
