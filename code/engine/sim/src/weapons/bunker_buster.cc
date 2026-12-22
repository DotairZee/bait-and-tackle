// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/bunker_buster.hh>

#include <effects/effects.hh>
#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <weapons/projectile_sound.hh>
#include <world/crater.hh>
#include <world/entities.hh>
#include <world/explosions.hh>
#include <world/physics.hh>

#include <wh/ids/sound_ids.hh>
#include <wh/math/fixed.hh>

#include <cstddef>
#include <cstdint>

namespace wh::sim {

namespace {

using math::Fixed;

// Its tunnel is cut as the Mole Bomb's is, wide enough for a worm.
constexpr std::size_t TUNNEL_CUT = 1;
// It drills on while there is land within this many pixels below it.
constexpr std::int32_t DRILL_FLOOR = 6;
// Every third frame chips fly up out of the tunnel, across 0.15 of a turn
// and up to 20 pixels out, as the Mole Bomb's do.
constexpr std::uint32_t CHIP_FRAMES = 3;
constexpr std::int32_t CHIP_SPREAD = 0x2666;
constexpr std::int32_t CHIP_REACH = 20;
constexpr std::int32_t STRAIGHT_UP = 0;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;

void hold_still(EntityBlock& entity) {
    entity.speed_x = {};
    entity.speed_y = {};
    entity.spin = 0;
    entity.settle_hold = 1;
}

// The turn waits for it, and the camera looks at it.
void keep_watched(MatchState& match, const EntityBlock& entity) {
    hold_physics(match, HELD_PHYSICS_FRAMES);
    record_weapon_focus(match, entity.x, entity.y, false);
}

// Nothing more to drill: it falls on.
void fall_on(Projectile& projectile, MatchDelivery& delivery) {
    EntityBlock& entity = projectile.entity.block;
    projectile.block.shot.flight = Flight::BUNKER_BUSTER;
    entity.settle_hold = 0;
    entity.speed_y = Fixed::from_raw(DRILL_STEP);
    stop_flight_sound(delivery);
}

}  // namespace

void start_drilling(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.shot.flight = Flight::BUNKER_DRILLING;
    hold_still(projectile.entity.block);
    start_flight_sound(delivery, projectile.entity.block, looping_sound_id(ids::EffectSample::DRILL));
}

DrillStep drill_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    hold_still(entity);
    keep_watched(match, entity);
    if (++block.dig_time > DRILL_FRAMES) {
        return DrillStep::EXPLODES;
    }

    const std::int32_t x = entity.x.whole();
    const std::int32_t y = entity.y.whole();
    if (y >= match.data.frame.water_level) {
        fall_on(projectile, delivery);
        return DrillStep::GOES_ON;
    }

    if (match.data.frame.frame % CHIP_FRAMES == 0) {
        throw_chips(delivery, entity.x, entity.y, STRAIGHT_UP, CHIP_SPREAD, CHIP_REACH);
    }

    cut_landscape(delivery, TUNNEL_CUT, x, y);
    // What is in its way now is no land it can cut: a worm, an oil drum, a
    // crate, or land nothing cuts.
    if (!move_to(match, delivery.self(), entity.x, entity.y + Fixed::from_raw(DRILL_STEP))) {
        return DrillStep::EXPLODES;
    }

    if (!cut_meets_landscape(match, TUNNEL_CUT, x, y + DRILL_FLOOR)) {
        fall_on(projectile, delivery);
    }

    return DrillStep::GOES_ON;
}

void start_side_blasts(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.shot.flight = Flight::BUNKER_BLASTS;
    projectile.block.dig_frames = 0;
    stop_flight_sound(delivery);
}

DrillStep side_blast_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    hold_still(entity);
    keep_watched(match, entity);
    const std::int32_t since = block.dig_frames++;
    if (since % SIDE_BLAST_FRAMES != 0) {
        return DrillStep::GOES_ON;
    }

    const Fixed x = entity.x;
    const Fixed y = entity.y;
    const std::int32_t pair = since / SIDE_BLAST_FRAMES;
    const auto blast = [&](std::int32_t across) {
        explode(delivery, x + Fixed::from_int(across), y, block.shot.explosion_push_percent, block.shot.explosion_size,
                1, block.launch.team);
    };
    blast(pair * SIDE_BLAST_PIXELS);
    if (pair != 0) {
        blast(-pair * SIDE_BLAST_PIXELS);
    }

    return pair == SIDE_BLASTS ? DrillStep::GONE : DrillStep::GOES_ON;
}

}  // namespace wh::sim
