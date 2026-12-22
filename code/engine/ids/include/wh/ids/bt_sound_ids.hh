// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::BtSound -- the sounds Bait & Tackle's own weapons play, from its
// bt.dir. They take the sample numbers past the last a team's speech can
// have (499), so a Bait & Tackle match's bank holds them beside the game's
// own; a WA match plays none of them.
#pragma once

#include <wh/ids/sound_ids.hh>

#include <cstdint>
#include <utility>

namespace wh::ids {

enum class BtSound : std::uint16_t {
    BOOMERANG_WHIRL = 500,  // its spin in flight (a loop)
    BOOMERANG_CATCH = 501,  // its worm catches it
    STICKY_SPLAT = 502,     // it sticks to the land
    BLACK_HOLE_OPEN = 503,  // the vortex opens
    BLACK_HOLE_HUM = 504,   // the vortex pulls (a loop)
    BLACK_HOLE_SWALLOW = 505,  // something reaches its middle
    BLACK_HOLE_CLOSE = 506,  // its turns are over
    SENTRY_DEPLOY = 507,     // it stands guard
    SENTRY_LOCK = 508,       // it locks on to a worm
    SENTRY_TURN = 509,       // its gun turns (a loop)
    SENTRY_SHOT = 510,  // a bullet
    SENTRY_OFF = 511,  // a black hole switches it off
    BUFFALO_SNORT = 512,  // it charges on
    GAS_HISS = 513,       // the Gas Pump pumps (a loop)
    GAS_BURST = 514,      // a canister or a Gas Grenade lets its gas out
    FERRET_CHATTER = 515,  // one is let go
    TERMITE_GNAW = 516,   // one digs (a loop)
    LASER_CHARGE = 517,   // the beam is on its way
    LASER_BEAM = 518,     // it burns (a loop)
    TOTEM_CHANT = 519,    // it is set up, and each time it works
    MAGNET_ON = 520,      // it is switched on
    BATTERY_FIZZ = 521,   // it is about to go off, and shocks (a loop)
    BATTERY_ZAP = 522,    // a shock
    PRESENT_TICK = 523,   // it is left where it rests
    MARK_SET = 524,       // a worm is marked
    STEAL = 525,          // something is stolen
    LIGHTNING = 526,      // the bolt strikes
};

inline constexpr std::uint16_t FIRST_BT_SOUND = 500;
inline constexpr std::uint16_t LAST_BT_SOUND = 526;

// The sample a match's sound cue names for `sound`: the number past the
// game's own, carried as an effect's.
[[nodiscard]] constexpr EffectSample bt_effect(BtSound sound) {
    return static_cast<EffectSample>(std::to_underlying(sound));
}

}  // namespace wh::ids
