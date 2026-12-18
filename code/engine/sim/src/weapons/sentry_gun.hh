// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Sentry Gun (Worms 3, Worms 4 and later), never in a WA
// match: set down in front of its worm as Dynamite is, it guards where it
// stands. Once a turn it turns its gun to the nearest enemy worm it sees move
// within its range and fires a short burst. Explosions and blows wear down its
// health, and with none left it blows up. A team has one at a time; a black
// hole switches it off; a scheme may set some down on the land at the start.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/frame_rate.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// Worms 3's health and bullet damage.
inline constexpr std::int32_t SENTRY_HEALTH = 50;
inline constexpr std::int32_t SENTRY_BULLET_DAMAGE = 8;
// Three bullets a burst: up to 24 damage, near Worms 4's 25 a salvo.
inline constexpr std::int32_t SENTRY_BURST = 3;
// Each bullet strays from its aim by up to 8 degrees either way, as Worms 3's
// do, in sine-table units (0x10000 to a turn).
inline constexpr std::int32_t SENTRY_ERROR = 0x10000 * 8 / 360;
// How far it sees and shoots, in pixels.
inline constexpr std::int32_t SENTRY_RANGE = 240;
// Half a second to lock on before the first bullet, then a bullet every
// other frame.
inline constexpr std::int32_t SENTRY_LOCK_FRAMES = 25;
// Its gun turns at 90 degrees a second, as Worms 3's does, and fires once it
// points at its target, within a frame's turn.
inline constexpr std::int32_t SENTRY_TURN = 0x10000 / 4 / FRAMES_A_SECOND;
inline constexpr std::int32_t SENTRY_AIMED = SENTRY_TURN;
// The push each bullet gives, in 16.16 pixels a frame along its path.
inline constexpr std::int32_t SENTRY_PUSH = 0x8000;
// Its gun is this many pixels above its middle, and it stands on land within
// this many pixels below its middle.
inline constexpr std::int32_t SENTRY_GUN_HEIGHT = 6;
inline constexpr std::int32_t SENTRY_FOOT = 8;
// A bullet hits a worm whose middle it passes within this many pixels of.
inline constexpr std::int32_t SENTRY_BULLET_REACH = 8;

// What a standing gun is doing, kept in its block's homing_speed_y.
enum class SentryMode : std::int32_t {
    GUARDING,
    // A black hole reached it: it fires no more and holds on to nothing.
    SWITCHED_OFF,
    // Its team set down another, or a black hole swallowed it: it goes at its
    // next frame without a blast.
    TAKEN_DOWN,
};

[[nodiscard]] SentryMode sentry_mode(const ProjectileBlock& block);

// It has come to rest: it stands guard, gun pointing the way its worm faced,
// and its team hears that its shot is gone, so the turn may end while it
// stays. Any other gun its team set down is taken down.

void arm_sentry_gun(Projectile& projectile, MatchDelivery& delivery);

// Message EXPLOSION while it stands guard: the blast is taken from its health.
void sentry_gun_blasted(Projectile& projectile, const Message& message, MatchDelivery& delivery);

// Message PUSH while it stands guard: a blow's damage is taken from its
// health.
void sentry_gun_struck(Projectile& projectile, const Message& message);

// A black hole reached it, or swallowed it.
void switch_off_sentry_gun(Projectile& projectile);
void swallow_sentry_gun(Projectile& projectile);

// A gun set down at the match's start, by no team: it guards against every
// worm. The match's launcher owns it.
void set_down_sentry_gun(MatchDelivery& delivery, ObjectId launcher, math::Fixed x, math::Fixed y);

// A frame of the guarding gun. False once it has sunk or been taken down: the
// caller destroys it without a blast.
[[nodiscard]] bool sentry_gun_frame(Projectile& projectile, MatchDelivery& delivery);

}  // namespace wh::sim
