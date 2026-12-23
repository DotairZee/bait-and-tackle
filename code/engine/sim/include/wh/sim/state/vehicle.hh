// SPDX-License-Identifier: GPL-3.0-or-later
// A vehicle or a mounted gun on the map: Bait & Tackle's own, never in a WA
// match. A worm climbs in and drives it, or stands at it and fires it
// (worms/worm_riding.hh); objects/vehicle.hh moves it.
#pragma once

#include <wh/math/fixed.hh>
#include <wh/sim/checksum/stream_block.hh>
#include <wh/sim/state/entity_base.hh>
#include <wh/sim/state/kind_tag.hh>
#include <wh/sim/state/stream_keys.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim {

// What one is like, by kind. Lengths are in pixels, speeds in 16.16 pixels a
// frame.
struct VehicleTraits {
    std::int32_t health;
    // Its collision shape about its middle, a block whose lower corners are cut
    // off, so much across and up.
    std::int32_t width;
    std::int32_t height;
    std::int32_t corner_x;
    std::int32_t corner_y;
    // It leans along the ground so far either side of its middle; 0 for one
    // that stays upright.
    std::int32_t leans_over;
    std::int32_t mass;     // 16.16; a worm's is 1.0
    std::int32_t gravity;  // the share of a worm's it feels, 16.16
    std::int32_t top_speed;
    std::int32_t acceleration;
    std::int32_t braking;
    // Its jump: a leap ahead, or with the key pressed again as it crouches one
    // straight up and higher; so fast up and ahead; 0 for one that does not.
    std::int32_t leap_speed;
    std::int32_t leap_ahead;
    std::int32_t high_leap_speed;
    std::int32_t second_leap_speed;  // in the air; 0 for one with a single jump
    std::int32_t crouch;             // the frames before it leaves the ground
    std::int32_t air_steering;       // its acceleration off the ground
    std::int32_t climb;              // the rise it drives up in a step of one pixel
    // Its worm's middle and its gun's pivot, from its own middle, facing right.
    std::int32_t seat_x;
    std::int32_t seat_y;
    std::int32_t gun_x;
    std::int32_t gun_y;
    std::int32_t muzzle;  // from the gun's pivot along its aim
    std::int32_t reach;   // how far from its body a worm climbs in from
};

namespace vehicle_traits {

inline constexpr std::int32_t PIXEL = 0x10000;

// The mounted guns are alike but for how far their barrels reach. The worm
// stands on the platform, the gun is at its other end.
[[nodiscard]] constexpr VehicleTraits gun(std::int32_t muzzle) {
    return {.health = 50,
            .width = 46,
            .height = 26,
            .corner_x = 6,
            .corner_y = 5,
            .leans_over = 15,
            .mass = 2 * PIXEL,
            .gravity = PIXEL * 76 / 100,
            .top_speed = 0,
            .acceleration = 0,
            .braking = PIXEL / 10,
            .leap_speed = 0,
            .leap_ahead = 0,
            .high_leap_speed = 0,
            .second_leap_speed = 0,
            .crouch = 0,
            .air_steering = 0,
            .climb = 0,
            .seat_x = -9,
            .seat_y = -5,
            .gun_x = 14,
            .gun_y = -9,
            .muzzle = muzzle,
            .reach = 24};
}

// The health, the speeds, the jumps and the reach are W.M.D's brought to WA's
// scale, and so are the sizes against a worm, which is 26 pixels tall.
inline constexpr std::array<VehicleTraits, VEHICLE_KINDS> ALL{{
    {.health = 175,
     .width = 104,
     .height = 50,
     .corner_x = 22,
     .corner_y = 13,
     .leans_over = 36,
     .mass = 3 * PIXEL,
     .gravity = PIXEL * 1520 / 1000,
     .top_speed = PIXEL * 1630 / 1000,
     .acceleration = PIXEL * 33 / 1000,
     .braking = PIXEL * 360 / 1000,
     .leap_speed = PIXEL * 7000 / 1000,
     .leap_ahead = PIXEL * 2300 / 1000,
     .high_leap_speed = PIXEL * 8500 / 1000,
     .second_leap_speed = 0,
     .crouch = 20,
     .air_steering = PIXEL * 78 / 1000,
     .climb = 4,
     .seat_x = 3,
     .seat_y = -34,
     .gun_x = 8,
     .gun_y = -23,
     .muzzle = 39,
     .reach = 38},
    {.health = 85,
     .width = 56,
     .height = 74,
     .corner_x = 12,
     .corner_y = 8,
     .leans_over = 0,
     .mass = PIXEL * 12 / 10,
     .gravity = PIXEL * 760 / 1000,
     .top_speed = PIXEL * 5040 / 1000,
     .acceleration = 0,
     .braking = PIXEL * 100 / 1000,
     .leap_speed = 0,
     .leap_ahead = 0,
     .high_leap_speed = 0,
     .second_leap_speed = 0,
     .crouch = 0,
     .air_steering = 0,
     .climb = 0,
     .seat_x = 10,
     .seat_y = 0,
     .gun_x = 14,
     .gun_y = 21,
     .muzzle = 22,
     .reach = 38},
    {.health = 140,
     .width = 48,
     .height = 86,
     .corner_x = 8,
     .corner_y = 6,
     .leans_over = 0,
     .mass = 3 * PIXEL,
     .gravity = PIXEL * 1140 / 1000,
     .top_speed = PIXEL * 1870 / 1000,
     .acceleration = PIXEL * 170 / 1000,
     .braking = PIXEL * 230 / 1000,
     .leap_speed = PIXEL * 7500 / 1000,
     .leap_ahead = PIXEL * 2600 / 1000,
     .high_leap_speed = PIXEL * 9100 / 1000,
     .second_leap_speed = 0,
     .crouch = 20,
     .air_steering = PIXEL * 150 / 1000,
     .climb = 6,
     .seat_x = 8,
     .seat_y = -26,
     .gun_x = 0,
     .gun_y = 0,
     .muzzle = 36,
     .reach = 38},
    {.health = 160,
     .width = 92,
     .height = 44,
     .corner_x = 20,
     .corner_y = 11,
     .leans_over = 26,
     .mass = PIXEL * 25 / 10,
     .gravity = PIXEL * 1330 / 1000,
     .top_speed = PIXEL * 1630 / 1000,
     .acceleration = PIXEL * 26 / 1000,
     .braking = PIXEL * 360 / 1000,
     .leap_speed = PIXEL * 5300 / 1000,
     .leap_ahead = PIXEL * 1800 / 1000,
     .high_leap_speed = PIXEL * 6600 / 1000,
     .second_leap_speed = 0,
     .crouch = 20,
     .air_steering = PIXEL * 91 / 1000,
     .climb = 4,
     .seat_x = -5,
     .seat_y = -6,
     .gun_x = 45,
     .gun_y = -4,
     .muzzle = 38,
     .reach = 38},
    {.health = 120,
     .width = 90,
     .height = 38,
     .corner_x = 18,
     .corner_y = 10,
     .leans_over = 24,
     .mass = PIXEL * 23 / 10,
     .gravity = PIXEL * 1440 / 1000,
     .top_speed = PIXEL * 3360 / 1000,
     .acceleration = PIXEL * 224 / 1000,
     .braking = PIXEL * 96 / 1000,
     .leap_speed = PIXEL * 11300 / 1000,
     .leap_ahead = 0,
     .high_leap_speed = PIXEL * 12400 / 1000,
     .second_leap_speed = PIXEL * 12700 / 1000,
     .crouch = 12,
     .air_steering = PIXEL * 166 / 1000,
     .climb = 5,
     .seat_x = 0,
     .seat_y = -8,
     .gun_x = 0,
     .gun_y = 0,
     .muzzle = 46,
     .reach = 38},
    gun(27),
    gun(38),
    gun(18),
    gun(25),
    gun(27),
}};

}  // namespace vehicle_traits

[[nodiscard]] constexpr const VehicleTraits& traits_of(VehicleKind kind) {
    return vehicle_traits::ALL.at(static_cast<std::size_t>(std::to_underlying(kind)));
}

// What it is in the middle of.
enum class VehicleAction : std::int32_t {
    NONE = 0,
    BURST = 1,  // its gun fires on by itself
    SLAM = 2,   // the Mech's fists come down
    POUND = 3,  // the Mech falls on what is below it
    DRILL = 4,  // the Drillboat drives where its drill points
    FLIP = 5,   // the Rocket Car shoots up and turns over backwards
};

// The frames the Rocket Car's flip takes.
inline constexpr std::int32_t FLIP_FRAMES = 85;

struct VehicleBlock {
    VehicleKind kind = VehicleKind::TANK;
    std::int32_t health = 0;
    // Its worm, 1-based both; 0 for none.
    std::int32_t team = 0;
    std::int32_t worm = 0;
    std::int32_t facing = 1;  // -1 left, 1 right
    // Its gun's angle in 16.16 as a worm's: 0 straight down, 0x8000 level,
    // 0x10000 straight up; the Tank's and the Mortar's from its body, the
    // others' whatever way it leans. The Helicopter's stays straight down, the
    // Drillboat's drill in line with its hull.
    std::int32_t aim = 0x8000;
    // The Drillboat's as it bores, 0x10000 to a turn: how far down it goes, or up.
    std::int32_t heading = 0;
    std::int32_t boring = 0;  // frames it is still held by the land it cuts into
    // The Helicopter's rotor pushes it so hard, 16.16 pixels a frame each frame.
    std::int32_t thrust_x = 0;
    std::int32_t thrust_y = 0;
    std::int32_t drive = 0;  // its speed along the ground, 16.16
    std::int32_t drive_left = 0;  // of a pixel, not yet driven
    std::int32_t jumps = 0;  // since it left the ground
    std::int32_t crouch = 0;  // frames until it jumps
    std::int32_t leaps_high = 0;
    std::int32_t falling = 0;  // its speed down in the air, 16.16
    std::int32_t afloat = 0;  // the Drillboat's on the water
    VehicleAction action = VehicleAction::NONE;
    std::int32_t action_frames = 0;  // since it began
    std::int32_t shots_left = 0;     // of a burst
    std::int32_t gun_wait = 0;       // frames until its gun fires again
    std::int32_t flash = 0;          // frames its muzzle still flashes (drawing)
    // What its worm's keys ask of it this frame: -1 left or down, 1 right or
    // up. It clears them once it has done as they say.
    std::int32_t steer = 0;
    std::int32_t lift = 0;
    // Set for as long as the rotor turns or the jets burn (drawing).
    std::int32_t lifting = 0;
    std::int32_t humming = 0;  // its engine is heard
    std::int32_t rolled = 0;  // how far it drove, 16.16 pixels (drawing)
    // How it leans, 0x10000 to a turn, clockwise, and how far below its shape's
    // foot the ground it leans on is, in pixels.
    std::int32_t lean = 0;
    std::int32_t sag = 0;
    std::int32_t raised = 0;  // how far above its foot the point it leans about is
    std::int32_t beam = 0;    // how far the Dubstep Gun's last beat went (drawing)
    std::int32_t puff_phase = 0;  // of its exhaust, its dust and its smoke
    std::int32_t parachute = 0;   // it comes down on one
    std::int32_t wrecked = 0;     // frames until it blows up, once its health is gone
    std::int32_t wrecked_by = 0;  // the team that did it
    // Set while a blast of its own goes off, which spares it.
    std::int32_t own_blast = 0;
    std::int32_t handle_slot = 0;
    std::uint32_t bubble_phase = 0;
};

static_assert(StreamBlock<VehicleBlock>);

struct Vehicle {
    static constexpr KindTag KIND_TAG = KindTag::VEHICLE;
    StreamKeys keys;
    EntityBase entity;
    VehicleBlock block;
};

// A worm sits inside, or stands at it.
[[nodiscard]] constexpr bool occupied(const VehicleBlock& block) { return block.team != 0; }

}  // namespace wh::sim
