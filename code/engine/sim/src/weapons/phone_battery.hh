// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Dodgy Phone Battery (Worms W.M.D), never in a WA match:
// thrown as a grenade, it shocks the nearest worm a moment after it comes to
// rest, and the shock leaps from worm to worm, a little weaker each time.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// W.M.D's: 1.8 seconds at rest, then up to ten shocks half a second apart, of
// 50 damage down to 5, each up to 450 pixels far.
inline constexpr std::int32_t BATTERY_REST_FRAMES = FRAMES_A_SECOND * 9 / 5;
inline constexpr std::int32_t BATTERY_SHOCK_FRAMES = FRAMES_A_SECOND / 2;
inline constexpr std::int32_t BATTERY_SHOCKS = 10;
inline constexpr std::int32_t BATTERY_FIRST_DAMAGE = 50;
inline constexpr std::int32_t BATTERY_DAMAGE_STEP = 5;
inline constexpr std::int32_t BATTERY_REACH = 450;

// It has come to rest (BATTERY_LIVE). Its block's dig_frames counts down to
// the next shock and surfaced the shocks it has given; the worms it has
// shocked are bits of homing_speed_x and homing_speed_y, eight for each of
// three teams in each; its last shock went from (dig_speed_x, dig_speed_y) to
// (dig_x, dig_y).
void short_circuit(Projectile& projectile, MatchDelivery& delivery);

// A frame of it. False once it has shocked every worm it can.
[[nodiscard]] bool battery_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
