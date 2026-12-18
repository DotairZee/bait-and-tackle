// SPDX-License-Identifier: GPL-3.0-or-later
// What Bait & Tackle's Sentry Gun is doing, as its block keeps it, for the
// simulation and for whatever draws it (weapons/sentry_gun.hh in wh-sim).
#pragma once

#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

// What a standing gun is doing, kept in its block's homing_speed_y.
enum class SentryMode : std::int32_t {
    GUARDING,
    // A black hole reached it: it fires no more and holds on to nothing.
    SWITCHED_OFF,
    // Its team set down another, or a black hole swallowed it: it goes at its
    // next frame without a blast.
    TAKEN_DOWN,
};

[[nodiscard]] inline SentryMode sentry_mode(const ProjectileBlock& block) {
    return static_cast<SentryMode>(block.homing_speed_y);
}

// The bullets left of its burst, kept in its block's surfaced: above 0 while
// it fires.
[[nodiscard]] inline std::int32_t sentry_bullets_left(const ProjectileBlock& block) { return block.surfaced; }

}  // namespace wh::sim
