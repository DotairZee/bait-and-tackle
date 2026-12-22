// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/rope_sheep.hh>

#include <match/send.hh>
#include <weapons/drone.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/walking_shot.hh>
#include <world/entities.hh>
#include <world/entity_sound.hh>
#include <world/line.hh>
#include <world/physics.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sound_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/state/match_state.hh>

#include <algorithm>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;

// The rope goes up, 30 degrees toward the way it faces. Half a turn is
// straight up, as the Ninja Rope's angle counts.
constexpr std::int32_t LEAN = 0x10000 * 30 / 360;
constexpr std::int32_t STRAIGHT_UP = 0x8000;
constexpr std::int32_t SHORTEST_HOLD = 10;  // pixels, as the Ninja Rope's
constexpr std::int32_t ROPE_SOUND_PRIORITY = 3;
// A turn key's push a frame on the rope, as a worm's walking key's, and in the
// air.
constexpr std::int32_t SWING_PUSH = 0x1999;
constexpr std::int32_t AIR_PUSH = 0x1000;
constexpr std::int32_t HANGING_BOOST_ANGLE = 15073;

void leave_ground(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.shot.flight = Flight::ROPE_SHEEP;
    projectile.block.shot.sprite = std::to_underlying(ids::BtSprite::ROPE_SHEEP);
    fly_by_keys(projectile, delivery);
}

void let_go(Projectile& projectile) {
    projectile.entity.block.projectile_physics = 0;
    projectile.entity.arc.clear();
}

void throw_line(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    --block.dig_frames;
    queue_sound_at(delivery, entity, ids::EffectSample::NINJA_ROPE_FIRE, ROPE_SOUND_PRIORITY);
    const std::int32_t turned = math::wrapping_sub(STRAIGHT_UP, math::wrapping_mul(block.direction, LEAN));
    const math::Angle angle{static_cast<std::uint16_t>(turned)};
    const std::int32_t sine = math::sine(angle).raw();
    const std::int32_t cosine = math::cosine(angle).raw();
    const std::int32_t caught = cast_ray(match, entity.x.raw(), entity.y.raw(), sine, cosine, ROPE_SHEEP_REACH);
    if (caught < SHORTEST_HOLD) {
        return;
    }

    const std::int32_t anchor_x = math::wrapping_add(entity.x.raw(), math::wrapping_mul(caught, sine));
    const std::int32_t anchor_y = math::wrapping_add(entity.y.raw(), math::wrapping_mul(caught, cosine));
    // Its reach is always one a line can have.
    static_cast<void>(attach_line(match, projectile.entity, anchor_x, anchor_y, Fixed::from_int(caught).raw(),
                                  math::wrapping_neg(turned)));
    entity.boost_angle = HANGING_BOOST_ANGLE;
    queue_sound_at_point(delivery, Fixed::from_raw(anchor_x), Fixed::from_raw(anchor_y),
                         ids::EffectSample::NINJA_ROPE_IMPACT, ROPE_SOUND_PRIORITY);
}

}  // namespace

bool throws_ropes(const ShotConfig& shot) {
    return shot.flight == Flight::WALKING && shot.detonation == Detonation::ACTS;
}

bool hangs(const Projectile& projectile) { return projectile.entity.block.projectile_physics != 0; }

bool rope_sheep_key(Projectile& projectile, MatchDelivery& delivery) {
    if (hangs(projectile)) {
        let_go(projectile);
        return true;
    }

    if (projectile.block.dig_frames <= 0) {
        return false;
    }

    if (projectile.block.shot.flight == Flight::WALKING) {
        leave_ground(projectile, delivery);
    }

    throw_line(projectile, delivery);
    return true;
}

void rope_sheep_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    collect_crates_in_flight(projectile, delivery);
    const EntityBlock& entity = projectile.entity.block;
    if (hangs(projectile) || entity.drowned != 0 ||
        probe_position(delivery.context(), delivery.self(), entity.x, entity.y + Fixed::from_int(1))) {
        return;
    }

    // It is on its feet again, and walks on.
    block.shot.flight = Flight::WALKING;
    block.shot.sprite = block.first_shot.sprite;
    block.phase = WalkPhase::WALKING;
    if (block.launch.team != 0) {
        send_manager(delivery, FlightEnded{.team = block.launch.team});
    }
}

void swing_rope_sheep(Projectile& projectile, std::int32_t way, MatchDelivery& delivery) {
    projectile.block.direction = way;
    const bool on_rope = hangs(projectile);
    impulse(delivery, delivery.self(), math::wrapping_mul(way, on_rope ? SWING_PUSH : AIR_PUSH),
            on_rope ? SWING_PUSH : 0, 0);
}

}  // namespace wh::sim
