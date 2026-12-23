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
    CHAINSAW_RUN = 527,  // it cuts (a loop)
    WHOOPSIE_BOUNCE = 528,  // it bounces
    MONKEY_SCREECH = 529,  // it drops something
    ROTOR = 530,  // Boggy B comes down (a loop)
    TELEPORT_ZAP = 531,  // its bolt flies
    SHIELD_UP = 532,  // a worm is shielded, and the shield works
    KNOCK_OUT = 533,  // a worm is knocked out
    EQUALISE = 534,  // health is shared
    DIG_GRAVE = 535,  // a grave is dug up
    CHARM = 536,  // a Worm Charm works
    FLARE_BURN = 537,  // a flare burns (a loop)
    DRONE_FLY = 538,  // it flies (a loop)
    TONGUE_LASH = 539,  // the Tasty Worm Lick's or the Worm Stinger's chain shoots out
    STING = 540,  // a stinger pricks a worm
    ROCKET_FALL = 541,  // the W1 comes down
    CAN_CLATTER = 542,  // a can hits something
    COMET_ROAR = 543,  // the comet falls (a loop)
    DICE_ROLL = 544,  // the die settles
    CRACKER_SNAP = 545,  // it goes off
    VOODOO_PIN = 546,  // a worm is bewitched, and its harm comes back
    EMP_PULSE = 547,  // its pulse
    VIRUS_BUBBLE = 548,  // the germs drift (a loop)
    LASER_PEW = 549,  // a bolt of the Luzi or the Laser Shotgun
    CHAINSAW_START = 550,  // its cord is pulled, and it catches
    CHAINSAW_BITE = 551,  // it cuts into something
    PROD_POKE = 552,  // a prod
    FIZZLE = 553,  // a weapon finds nothing to work on
    TANK_ENGINE = 554,  // it rolls (a loop, as every engine)
    TANK_SHOT = 555,  // its gun
    HELICOPTER_FLY = 556,  // its rotor (a loop)
    MECH_STEP = 557,  // a foot comes down
    MECH_JETS = 558,  // it glides (a loop)
    MECH_SWING = 559,  // its arms go up to slam
    BOAT_ENGINE = 560,  // the Drillboat's
    BOAT_DRILL = 561,  // its drill turns (a loop)
    CAR_ENGINE = 562,  // the Rocket Car's
    CAR_BOOST = 563,  // its rocket lights
    MOUNTED_SHOT = 564,  // a round of a machine gun, or of the Helicopter's
    SNIPER_SHOT = 565,  // the mounted Sniper Rifle
    MORTAR_SHOT = 566,  // the mounted Mortar
    DUBSTEP_BEAT = 567,  // a beat of the Dubstep Gun
    VEHICLE_HATCH = 568,  // a worm gets in or out
};

inline constexpr std::uint16_t FIRST_BT_SOUND = 500;
inline constexpr std::uint16_t LAST_BT_SOUND = 568;

// The sample a match's sound cue names for `sound`: the number past the
// game's own, carried as an effect's.
[[nodiscard]] constexpr EffectSample bt_effect(BtSound sound) {
    return static_cast<EffectSample>(std::to_underlying(sound));
}

}  // namespace wh::ids
