// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/termite.hh>

#include <effects/effects.hh>
#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/weapon_settings.hh>
#include <world/crater.hh>
#include <world/entities.hh>
#include <world/physics.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/fixed.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t FULL_TURN = 0x10000;
constexpr std::int32_t DEGREES_A_TURN = 360;
// Its tunnel is cut as the Mole Bomb's is, wide enough for a worm.
constexpr std::size_t TUNNEL_CUT = 1;
// It looks for land this many pixels ahead, and stays this far above the
// water; with none ahead it looks to each side in eight steps of 22.5
// degrees, and turns that way by up to 9 degrees a frame.
constexpr std::int32_t LOOK_AHEAD = 20;
constexpr std::int32_t WATER_GAP = 24;
constexpr std::int32_t LOOK_STEPS = 8;
constexpr std::int32_t LOOK_STEP = FULL_TURN / 16;
constexpr std::int32_t MOST_TURN = FULL_TURN * 9 / DEGREES_A_TURN;
// Ten frames without land to dig and it is done.
constexpr std::int32_t PATIENCE = 10;
constexpr std::uint32_t CHIP_FRAMES = 3;
constexpr std::int32_t CHIP_SPREAD = 0x2666;
constexpr std::int32_t CHIP_REACH = 12;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;

math::Angle way(std::int32_t heading) { return math::Angle{static_cast<std::uint16_t>(heading & (FULL_TURN - 1))}; }

// Whether there is land to dig that way, clear of the water.
bool land_ahead(MatchState& match, const EntityBlock& entity, std::int32_t heading) {
    const Fixed x = entity.x + Fixed::from_raw(math::cosine(way(heading)).raw() * LOOK_AHEAD);
    const Fixed y = entity.y + Fixed::from_raw(math::sine(way(heading)).raw() * LOOK_AHEAD);
    return y.whole() < match.data.frame.water_level - WATER_GAP &&
           cut_meets_landscape(match, TUNNEL_CUT, x.whole(), y.whole());
}

// How it turns this frame to keep to the land: not at all with land ahead of
// it or nowhere, otherwise toward the nearest way that has some.
std::int32_t turn_to_land(MatchState& match, const EntityBlock& entity, std::int32_t heading) {
    if (land_ahead(match, entity, heading)) {
        return 0;
    }

    for (std::int32_t step = 1; step <= LOOK_STEPS; ++step) {
        if (land_ahead(match, entity, heading + (step * LOOK_STEP))) {
            return MOST_TURN;
        }

        if (land_ahead(match, entity, heading - (step * LOOK_STEP))) {
            return -MOST_TURN;
        }
    }

    return 0;
}

}  // namespace

void start_digging(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    const std::int32_t place = block.fragments[pack_fragment::PLACE];
    const std::int32_t below_level =
        FULL_TURN * (TERMITE_FIRST_DEGREES + (place * TERMITE_PART_DEGREES)) / DEGREES_A_TURN;
    block.shot.flight = Flight::TERMITE_DIGGING;
    block.direction = block.launch.speed_x.raw() < 0 ? -1 : 1;
    block.heading = block.direction > 0 ? below_level : (FULL_TURN / 2) - below_level;
    block.dig_time = 0;
    block.dig_frames = PATIENCE;
    block.surfaced = 0;
    entity.settle_hold = 1;
    // It passes everything: only land is dug.
    entity.collides_with = 0;
    start_flight_sound(delivery, entity, bt_looping_sound_id(ids::BtSound::TERMITE_GNAW));
}

bool termite_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(match, HELD_PHYSICS_FRAMES);
    record_weapon_focus(match, entity.x, entity.y, false);
    if (block.dig_time == TERMITE_FRAMES || block.dig_frames == 0) {
        return false;
    }

    if (block.dig_time % TERMITE_ARC_FRAMES == 0) {
        const auto roll = static_cast<std::int32_t>(draw_match_random(match) & 0xFFFFU) - (FULL_TURN / 2);
        block.surfaced = 2 * TERMITE_ARC_TURN * roll / FULL_TURN / TERMITE_ARC_FRAMES;
    }

    ++block.dig_time;
    const std::int32_t to_land = turn_to_land(match, entity, block.heading);
    block.heading = (block.heading + (to_land != 0 ? to_land : block.surfaced)) & (FULL_TURN - 1);
    const Fixed x = entity.x + Fixed::from_raw(math::cosine(way(block.heading)).raw() * TERMITE_PIXELS_A_FRAME);
    const Fixed y = entity.y + Fixed::from_raw(math::sine(way(block.heading)).raw() * TERMITE_PIXELS_A_FRAME);
    static_cast<void>(move_to(match, delivery.self(), x, y));
    block.direction = math::cosine(way(block.heading)).raw() < 0 ? -1 : 1;
    if (cut_meets_landscape(match, TUNNEL_CUT, x.whole(), y.whole())) {
        block.dig_frames = PATIENCE;
    } else {
        --block.dig_frames;
    }

    if (match.data.frame.frame % CHIP_FRAMES == 0) {
        throw_chips(delivery, x, y, (block.heading - (FULL_TURN / 4)) & (FULL_TURN - 1), CHIP_SPREAD, CHIP_REACH);
    }

    cut_landscape(delivery, TUNNEL_CUT, x.whole(), y.whole());
    return true;
}

}  // namespace wh::sim
