// SPDX-License-Identifier: GPL-3.0-or-later
// A projectile's stream state: the entity base and the 0x2D8 bytes after its
// tag 11 (the projectile's serializer). A weapon fires one under the object
// with registry keys (0, 25).
#pragma once

#include <wh/math/fixed.hh>
#include <wh/sim/checksum/stream_block.hh>
#include <wh/sim/state/entity_base.hh>
#include <wh/sim/state/kind_tag.hh>
#include <wh/sim/state/stream_keys.hh>

#include <array>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

// What the firing worm hands the projectile (11 dwords).
struct LaunchParams {
    std::int32_t team = 0;     // the firing team, 0 for none
    std::int32_t worm = 0;
    math::Fixed x;
    math::Fixed y;
    math::Fixed speed_x;
    math::Fixed speed_y;
    math::Fixed target_x;      // the worm's cursor target
    math::Fixed target_y;
    // Nonzero picks the weapon's second shot, and how far along its
    // cycle the shot starts.
    std::int32_t cycle = 0;
    std::int32_t bounce = 0;   // the worm's bounce setting, 30 or 60 percent
    std::int32_t fuse_ms = 0;  // the worm's fuse setting

    friend bool operator==(const LaunchParams&, const LaunchParams&) = default;
};

static_assert(sizeof(LaunchParams) == 0x2C);
static_assert(StreamBlock<LaunchParams>);

// How a shot flies (ShotConfig::flight), named after the weapons of WA.exe's
// own table whose shots fly each way.
enum class Flight : std::int32_t {
    NONE = 0,         // the entity's physics alone; a homing shot that drowns becomes one
    HOMING = 1,       // turns toward its target: the Homing Missile, the Homing Pigeon, the Magic Bullet
    BALLISTIC = 2,    // flies, bounces and rolls: the Bazooka, the Mortar, the grenades and bombs, Dynamite
    WALKING = 3,      // walks along the ground: the sheep, the Mole Bomb, the Skunk, the walkers
    BURROWING = 4,    // digs through the landscape: the Mole Bomb's second shot
    UNKNOWN_5 = 5,  // bounces as a ballistic shot does; no weapon of WA.exe's table flies so
    // Bait & Tackle's own, never in a WA match: flies as a ballistic shot
    // until it first touches land, then holds there: the Sticky Grenade.
    STICKY = 6,
    // Bait & Tackle's own, never in a WA match: the Boomerang. Thrown, it flies
    // as a ballistic shot, pushes the worms it hits and sticks into the land
    // it touches; its worm's fire key turns it back (BOOMERANG_BACK).
    BOOMERANG = 7,
    // The Boomerang on its way back: it turns toward its worm as a homing shot
    // turns toward its target, and its worm catches it.
    BOOMERANG_BACK = 8,
    // Bait & Tackle's own, never in a WA match: the Black Hole Grenade's
    // container, which flies as a ballistic shot and opens where it comes to
    // rest (BLACK_HOLE_OPEN).
    BLACK_HOLE = 9,
    // The open vortex, which stays for three turns. It keeps the turn it
    // opened in in its block's dig_time, the turn its pull last began in in
    // heading, the frames left of that pull in dig_frames, and its health in
    // fuse_left_ms.
    BLACK_HOLE_OPEN = 10,
    // Bait & Tackle's own, never in a WA match: the Sentry Gun, set down as
    // Dynamite is, which falls as a ballistic shot and stands guard where it
    // comes to rest (SENTRY_ARMED).
    SENTRY = 11,
    // The gun standing guard. It keeps its team in its block's dig_time, its
    // gun's angle in heading, the turn it last fired its burst in in
    // jump_sound_frame, its health in fuse_left_ms, the frames to its next
    // bullet in dig_frames, the bullets left of its burst in surfaced, its
    // target's object in homing_speed_x and what it is doing in
    // homing_speed_y (SentryMode).
    SENTRY_ARMED = 12,
    // Bait & Tackle's own, never in a WA match: the Bunker Buster, which falls
    // from above as a ballistic shot and starts to drill where it touches land.
    BUNKER_BUSTER = 13,
    // It drills straight down, its block's dig_time counting the frames it has
    // drilled for; where the land under it ends it falls on (BUNKER_BUSTER).
    BUNKER_DRILLING = 14,
    // The Super Bunker Buster set off as it drilled: its blasts go off one
    // after another, on both sides and farther out, dig_frames counting the
    // frames since the first.
    BUNKER_BLASTS = 15,
    // Bait & Tackle's own, never in a WA match: a Termite, which falls as a
    // ballistic shot and starts to dig where it touches land.
    TERMITE = 16,
    // It digs a winding tunnel along its heading, which turns by surfaced each
    // frame; dig_time counts the frames it has dug for.
    TERMITE_DIGGING = 17,
    // Bait & Tackle's own, never in a WA match: the OMG Strike's satellite. It
    // holds still high above and behind its target; dig_time counts its frames.
    LASER = 18,
    // Bait & Tackle's own, never in a WA match: Worship's totem, which falls as
    // a ballistic shot and stands where it comes to rest...
    TOTEM = 19,
    // ...its block's dig_time its team, and heading the turn it last worked for.
    TOTEM_STANDING = 20,
    // Bait & Tackle's own, never in a WA match: the Electromagnet, on its way
    // down as the totem is...
    MAGNET = 21,
    // ...and at work: its fuse is its health, its direction 1 where it draws
    // metal and -1 where it pushes it away.
    MAGNET_STANDING = 22,
    // Bait & Tackle's own, never in a WA match: the Dodgy Phone Battery, thrown
    // as a ballistic shot...
    BATTERY = 23,
    // ...and at rest, shocking worm after worm (weapons/phone_battery.hh).
    BATTERY_LIVE = 24,
    // Bait & Tackle's own, never in a WA match: the Unwanted Present, on its way
    // down...
    PRESENT = 25,
    // ...and waiting, its block's heading the turn it goes off after.
    PRESENT_WAITING = 26,
    // Bait & Tackle's own, never in a WA match: what acts on the cursor's
    // target at once (weapons/pointed.hh). The Lightning Strike's bolt, its
    // block's dig_time counting its frames...
    LIGHTNING = 27,
    // ...Marked for Death's mark...
    MARK = 28,
    // ...and the thief's hand...
    STEAL = 29,
    // ...the Teleswap's, which takes the cursor's worm to its own worm's place
    // and its own to the other's...
    SWAP = 30,
    // ...the Teleshield's, which closes round the cursor's worm...
    SHIELD = 31,
    // ...Boggy B on his swing, dig_time counting his frames and dig_frames those
    // left until his grenade lands, once he has thrown it
    // (weapons/sky_drops.hh)...
    SWINGER = 32,
    // ...the Winged Monkey, dig_time counting its frames...
    MONKEY = 33,
    // ...the Crate Strike, crates from its first frame on...
    CRATE_DROP = 34,
    // ...and what flies across for the Bovine Blitz: each press of its worm's
    // fire key drops a cow, dig_frames counting those left, surfaced the frames
    // until the next may go.
    COW_PLANE = 35,
    // One of its cows, which the wind carries, dig_time counting its frames,
    // until it stops gliding and falls.
    COW = 36,
    // Bait & Tackle's own, never in a WA match: a piece of the Mole Grenade,
    // which flies as a ballistic shot and burrows on where it touches land
    // (BURROWING).
    MOLE_BIT = 37,
    // Bait & Tackle's own, never in a WA match: the Whoopsie Cushion, which
    // bounces about, letting out gas, until it lies still
    // (weapons/whoopsie.hh).
    WHOOPSIE = 38,
    // Bait & Tackle's own, never in a WA match: the Dice Bomb, thrown...
    DICE = 39,
    // ...and lying with a face up, its block's surfaced, for a moment before it
    // goes off (weapons/dice_bomb.hh).
    DICE_LYING = 40,
    // Bait & Tackle's own, never in a WA match: a Worm Charm, on its way
    // down...
    CHARM = 41,
    // ...and at work, its block's direction 1 for luck and -1 for none, heading
    // the turn it last worked for and its fuse its health
    // (weapons/worm_charm.hh).
    CHARM_STANDING = 42,
    // Bait & Tackle's own, never in a WA match: the Flare, set down...
    FLARE = 43,
    // ...and burning, for the crates to find, from the turn in heading on
    // (weapons/flare.hh).
    FLARE_BURNING = 44,
    // Bait & Tackle's own, never in a WA match: the Voodoo Doll, thrown...
    VOODOO = 45,
    // ...and standing, its fuse its health (weapons/voodoo_doll.hh).
    VOODOO_STANDING = 46,
    // Bait & Tackle's own, never in a WA match: Hailey's Comet's beacon, which
    // calls the comet where it comes to rest...
    BEACON = 47,
    // ...and the comet, on its way down to the beacon's place
    // (weapons/comet.hh).
    COMET = 48,
    // Bait & Tackle's own, never in a WA match: the Teleport Gun's bolt, which
    // flies straight and takes its worm to the last place on its way where it
    // fits, dig_x and dig_y (weapons/teleport_bolt.hh).
    TELEPORT_BOLT = 49,
    // Bait & Tackle's own, never in a WA match: the Drone, which the fire key
    // lifts and the turn keys push along (weapons/drone.hh).
    DRONE = 50,
    // Bait & Tackle's own, never in a WA match: the Sheep on a Rope in the air,
    // on its rope or off it, dig_frames the throws left; on the land it walks as
    // the Sheep does (weapons/rope_sheep.hh).
    ROPE_SHEEP = 51,
    // Bait & Tackle's own, never in a WA match: a bolt of the Luzi, surfaced its
    // bounces so far, dig_x and dig_y where it last turned, and dig_speed_x and
    // dig_speed_y where it turned before that (weapons/luzi.hh).
    LUZI = 52,
    // Bait & Tackle's own, never in a WA match: one of the Worm Stinger's chain
    // (weapons/chain.hh), which sticks in the land it touches...
    STINGER = 53,
    // ...and stings, with the rest of its chain, what comes near once surfaced
    // has counted down; dig_frames counts down after that.
    STINGER_SET = 54,
    // Bait & Tackle's own, never in a WA match: the W1 Rocket, waiting for its
    // turn, its block's heading (weapons/sky_drops.hh).
    ROCKET_WAITING = 55,
    // Bait & Tackle's own, never in a WA match: a Sentry Gun or an Electromagnet
    // an E.M.P. Grenade put out, dig_frames what it was (weapons/emp.hh).
    SWITCHED_OFF = 56,
    // Bait & Tackle's own, never in a WA match: a picture shown for a moment,
    // dig_time counting its frames: a beam from where it is to its target, or
    // a ring (weapons/shown.hh).
    SHOWN = 57,
    // Bait & Tackle's own, never in a WA match: the Drone with its time up,
    // falling until it touches something (weapons/drone.hh).
    DRONE_FALLING = 58,
};

// One of Bait & Tackle's weapons set down for turns, or its battery, on its way
// to where it comes to rest.
[[nodiscard]] constexpr bool comes_to_rest(Flight flight) {
    return flight == Flight::TOTEM || flight == Flight::MAGNET || flight == Flight::BATTERY ||
           flight == Flight::PRESENT || flight == Flight::DICE || flight == Flight::CHARM || flight == Flight::FLARE ||
           flight == Flight::VOODOO || flight == Flight::BEACON || flight == Flight::STINGER;
}

// One of them where it stands, for the turns it lasts.
[[nodiscard]] constexpr bool stands_for_turns(Flight flight) {
    return flight == Flight::TOTEM_STANDING || flight == Flight::MAGNET_STANDING || flight == Flight::PRESENT_WAITING ||
           flight == Flight::CHARM_STANDING || flight == Flight::FLARE_BURNING || flight == Flight::VOODOO_STANDING ||
           flight == Flight::STINGER_SET || flight == Flight::ROCKET_WAITING || flight == Flight::SWITCHED_OFF;
}

// A shot that flies, bounces and rolls, as WA's grenades do.
[[nodiscard]] constexpr bool flies_ballistic(Flight flight) {
    return flight == Flight::BALLISTIC || flight == Flight::UNKNOWN_5 || flight == Flight::STICKY ||
           flight == Flight::BOOMERANG || flight == Flight::BLACK_HOLE || flight == Flight::SENTRY ||
           flight == Flight::BUNKER_BUSTER || flight == Flight::TERMITE || flight == Flight::WHOOPSIE ||
           flight == Flight::DICE_LYING || flight == Flight::COW || flight == Flight::DRONE ||
           flight == Flight::DRONE_FALLING || comes_to_rest(flight);
}

// The Boomerang, on its way out or back.
[[nodiscard]] constexpr bool flies_as_boomerang(Flight flight) {
    return flight == Flight::BOOMERANG || flight == Flight::BOOMERANG_BACK;
}

// What the fire key does to a shot in flight (ShotConfig::detonation,
// message DETONATE).
enum class Detonation : std::int32_t {
    NONE = 0,
    EXPLODES = 1,   // at its next frame: the sheep, the Super Banana, the Salvation Army, the Skunk
    CUTS_FUSE = 2,  // its fuse is cut to under half a second
    // Bait & Tackle's own, never in a WA match: the Boomerang turns back
    // toward its worm.
    RETURNS = 3,
    // Bait & Tackle's own, never in a WA match: the Super Bunker Buster's
    // blasts start, once it drills.
    SPREADS = 4,
    // Bait & Tackle's own, never in a WA match: the shot does what it can do:
    // Boggy B throws, the Bovine Blitz drops its next cow, the Drone rises, and
    // the Sheep on a Rope throws its rope or lets go of it.
    ACTS = 5,
};

// What a shot leaves when it explodes (the first of the seven words
// its explosion sends).
enum class Fragments : std::int32_t {
    NONE = 0,
    SECOND_SHOTS = 1,  // the weapon's second shots: the clusters, the bananas, the launched sheep, the moles
    FIRE = 2,  // the Petrol Bomb's
    UNKNOWN_3 = 3,  // of the second shots too
    // Bait & Tackle's own, never in a WA match: the Poison Strike's canisters
    // poison the worms near them...
    POISON = 4,
    // ...the Gas Grenade lets out clouds of gas...
    GAS = 5,
    // ...the Ferrets and Termites come in packs: each lets go the next...
    PACK = 6,
    // ...of the crafted kinds some leave the Petrol Bomb's fire and clouds of
    // gas with it, and one the match's own mines, as W.M.D's Holy Mine Grenade
    // does...
    FIRE_AND_GAS = 7,
    MINES = 8,
    // ...the E.M.P. Grenade puts out what runs on current...
    PULSE = 9,
    // ...W.M.D's Electric Sheep shocks the worms near it...
    SHOCKS = 10,
    // ...and what comes in a chain lets go the next while it flies
    // (weapons/chain.hh).
    CHAIN = 11,
};

// One of a weapon's two shots (0xA8 bytes each, in its definition): how its
// projectile flies and what it does when it lands. A walking shot reads the
// bounce settings its own way (weapons/walking_shot.hh), and some flights keep
// their looks in them (wh/sim/state/shot_looks.hh).
struct ShotConfig {
    // The world lists it hits; an entity in one of them makes it
    // explode, and they are its collision layers.
    std::uint32_t hits;
    std::int32_t explosion_drop_percent;     // the explosion is this much of its size lower
    std::int32_t explosion_push_percent;
    std::int32_t explosion_size;
    std::int32_t explosion_size_variance;    // percent of the size, drawn
    std::int32_t cycle_length;
    std::int32_t sprite;                     // also its place in the cycle
    std::int32_t spin_mode;                  // how its sprite turns (drawing)
    std::int32_t trail_kind;                 // the smoke it leaves
    std::int32_t trail_rate;                 // puffs a frame, in 25ths
    std::int32_t trail_scale;
    std::int32_t bubble_rate;                // bubbles a frame under water, in 200ths
    std::int32_t speed_percent;              // of its speed kept every frame
    std::int32_t wind_percent;               // of the wind it feels
    std::int32_t wobble_percent;             // of a random push it gets every frame
    std::int32_t gravity_percent;
    std::int32_t fuse_shown_ms;
    std::int32_t fuse_ms;                    // 0 takes the worm's fuse setting
    std::int32_t flight_sound;  // its loop in flight
    // Once its fuse is out it explodes after a delay, which
    // counts down only while it rests if it waits for rest; the delay's first
    // frame queues a sound.
    std::int32_t delay_waits_for_rest;
    std::int32_t delay_sound;
    std::int32_t delay_ms;
    Detonation detonation;
    Flight flight;
    std::uint32_t extra_layers;              // more collision layers, for the ballistic and walking ones
    std::int32_t bounce_percent;             // 0 takes the worm's bounce setting
    std::int32_t friction_percent;
    // These four are read three ways: a bouncing shot's bounce settings (the
    // first its bounce's sound), a homing shot's second trail (kind, rate,
    // scale, bubble rate), which it leaves once it starts homing, and a
    // burrowing shot's digging sprites (wh/sim/state/shot_looks.hh).
    std::int32_t unknown_1;
    std::uint32_t bounce_directions;         // the sides, as bits, it bounces off
    std::int32_t reflect_percent;            // the chance a bounce reverses its run
    std::int32_t unknown_2;
    std::int32_t bounce_explosion_push;
    std::int32_t bounce_explosion_size;      // an explosion at every bounce, when set
    std::int32_t bounce_explosion_variance;
    std::int32_t bounces_left;               // it explodes at the last, when set
    // The rest, as a walking shot reads them:
    std::int32_t gas_delay_ms;               // once it runs out the shot gives off gas every frame
    std::int32_t gas_strength;  // the gas cloud's
    std::int32_t alternate_sprite;
    // Its two sprites in the air, taken in turn; a first one is what lets
    // the fire key take it into the air.
    std::int32_t air_sprite;
    std::int32_t second_air_sprite;
    std::int32_t take_off_sound;             // queued as it takes off
    std::int32_t air_sound;                  // its loop in the air
};

static_assert(sizeof(ShotConfig) == 0xA8);
static_assert(StreamBlock<ShotConfig>);

// A walking shot's part: a shot whose fire key takes it into the air (the
// Super Sheep) flies and is steered until it lands, and then walks on. Any
// shot explodes on what it hits once it has landed.
enum class WalkPhase : std::int32_t {
    WALKING = 0,
    FLYING = 1,  // its team's turn keys steer it
    LANDED = 2,
};

struct ProjectileBlock {
    std::int32_t unknown_1 = 0;
    std::int32_t homing_started = 0;       // its trail and sprite switch to the shot's second set
    std::int32_t homing_speed_x = 0;
    std::int32_t homing_speed_y = 0;
    std::int32_t in_water_announced = 0;   // its fall into the water has been heard
    std::int32_t drowned_handled = 0;
    std::int32_t trail_progress = 0;       // a puff or a bubble each time it passes 1.0
    // The Double Times a walking shot has picked up; 0x8000 below
    // logic version 210.
    std::int32_t double_times_taken = 0;
    std::int32_t unknown_2 = 0;        // 8 below logic version 210
    std::int32_t sparkle_progress = 0;
    std::int32_t sparkle_rate = 0;         // grows with its bounces, fades by a twentieth a frame
    std::int32_t spin_rate = 0;            // from where it was launched (drawing)
    std::int32_t handle_slot = 0;          // its slot in the entity-handle registry
    LaunchParams launch;
    std::int32_t shape = 0;                // its collision shape, from the weapon's definition
    std::int32_t fixed_power_percent = 0;  // a launch power that skips the charge
    // While set, the fuse's last 800 ms make the
    // nearest worm's team call out a line a match draw picks; it is cleared
    // then.
    std::int32_t fuse_ticks = 0;
    ShotConfig first_shot{};               // the weapon's first shot
    // From the weapon's definition; fragments_of reads the first, and the
    // second is the first shot's launch sound.
    std::array<std::int32_t, 7> fragments = {};
    ShotConfig second_shot{};              // the weapon's second shot
    ShotConfig shot{};                     // the shot it flies by
    std::int32_t fuse_left_ms = 0;
    std::int32_t delay_left = 0;
    std::int32_t delay_sound_queued = 0;
    std::int32_t just_launched = 0;        // cleared at the end of its first frame
    // Its next change of floating moves no camera; a flying
    // walking shot sets it while it is under the water.
    std::int32_t skip_splash_camera = 0;
    std::int32_t jump_sound_frame = 0;     // the frame a walking shot's jump last made its sound
    WalkPhase phase = WalkPhase::WALKING;
    std::int32_t heading = 0;              // a flying walking shot's, in sine-table units
    math::Fixed hit_speed_x;               // its speed when it hit what it explodes on
    math::Fixed hit_speed_y;
    std::int32_t gas_released = 0;  // its shot's gas delay ran out
    std::int32_t team_told = 0;           // its team heard message DETONATOR_ARMED
    // A burrowing shot underground: the frames it may go on without meeting
    // the landscape (10 while it digs), whether it has come out (its next
    // hit explodes it), and its path: the time along it, +0.1 a frame, from
    // where it went in at the speed it went in.
    std::int32_t dig_frames = 0;
    std::int32_t surfaced = 0;
    std::int32_t dig_time = 0;
    math::Fixed dig_x;
    math::Fixed dig_y;
    math::Fixed dig_speed_x;
    math::Fixed dig_speed_y;
    std::int32_t direction = 0;            // 1 or -1
    std::int32_t steer = 0;  // added to the heading at the next frame (messages STEER_LEFT, STEER_RIGHT)
    std::int32_t unknown_3 = 0;
};

static_assert(sizeof(ProjectileBlock) == 0x2D8);
static_assert(offsetof(ProjectileBlock, launch) == 0x34);
static_assert(offsetof(ProjectileBlock, shot) == 0x1D8);
static_assert(offsetof(ProjectileBlock, fuse_left_ms) == 0x280);
static_assert(offsetof(ProjectileBlock, direction) == 0x2CC);
static_assert(StreamBlock<ProjectileBlock>);

[[nodiscard]] constexpr Fragments fragments_of(const ProjectileBlock& block) {
    return static_cast<Fragments>(block.fragments[0]);
}

struct Projectile {
    static constexpr KindTag KIND_TAG = KindTag::PROJECTILE;
    StreamKeys keys;
    EntityBase entity;
    ProjectileBlock block;
    // Past the stream: a cluster shot set off by its team below logic
    // version 496; its fragments then owe the team a Detonate. The
    // constructors clear it.
    std::uint8_t detonated_early = 0;
};

}  // namespace wh::sim
