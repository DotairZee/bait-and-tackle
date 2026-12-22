// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Electromagnet (Worms Open Warfare 2, Worms Reloaded and
// Worms W.M.D), never in a WA match: set down on the land, it draws the metal
// shots and mines that fly near it, or pushes them away, as its worm's bounce
// setting chose, until its health is gone.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// Reloaded's health, and its reach of 80 units in pixels.
inline constexpr std::int32_t MAGNET_HEALTH = 50;
inline constexpr std::int32_t MAGNET_REACH = 250;
// Its force falls off with the distance: this over the pixels to it, in 16.16
// pixels a frame each frame. 125 pixels away it is as strong as gravity.
inline constexpr std::int32_t MAGNET_FORCE = 30 * 0x10000;

// It has come to rest: it is on (MAGNET_STANDING), its block's direction 1
// where it draws and -1 where it pushes away, its fuse its health.
void switch_on_magnet(Projectile& projectile, MatchDelivery& delivery);

// A frame of it, which pulls whatever metal is near. False once it has sunk.
[[nodiscard]] bool magnet_frame(Projectile& projectile, MatchDelivery& delivery);

// Harm costs it health; with none left it blows up.
void hurt_magnet(Projectile& projectile, std::int32_t harm);

}  // namespace wh::sim
