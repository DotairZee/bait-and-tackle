// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/drone.hh>

#include <effects/effects.hh>
#include <match/send.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/walking_shot.hh>
#include <world/entity_sound.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/state/layer.hh>

#include <algorithm>

namespace wh::sim {

namespace {

using math::Fixed;

// A turn key's push a frame, the fire key's lift, and the most speed it takes
// across and up, all in 16.16 pixels a frame.
constexpr std::int32_t PUSH_ACROSS = 0x4000;
constexpr std::int32_t LIFT = 0x28000;
constexpr std::int32_t MOST_ACROSS = 0x40000;
constexpr std::int32_t MOST_UP = 0x40000;
// Its rotors give out with a jerk upward; it then falls for this long at most.
constexpr std::int32_t FALL_HOP = 0x10000;
constexpr std::int32_t DRONE_FALLS_MS = 10000;
constexpr std::int32_t CRASH_SMOKE = 20;
constexpr std::int32_t CRASH_SOUND_PRIORITY = 5;

}  // namespace

void fly_by_keys(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.phase = WalkPhase::FLYING;
    if (projectile.block.launch.team != 0) {
        send_manager(delivery, FlightStarted{.team = projectile.block.launch.team});
    }
}

void drone_frame(Projectile& projectile, MatchDelivery& delivery) {
    if (projectile.block.just_launched != 0) {
        fly_by_keys(projectile, delivery);
        start_flight_sound(delivery, projectile.entity.block, bt_looping_sound_id(ids::BtSound::DRONE_FLY));
    }

    collect_crates_in_flight(projectile, delivery);
}

void drone_falls(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (block.phase == WalkPhase::FLYING) {
        block.phase = WalkPhase::WALKING;
        if (block.launch.team != 0) {
            send_manager(delivery, FlightEnded{.team = block.launch.team});
        }
    }

    block.shot.flight = Flight::DRONE_FALLING;
    block.shot.detonation = Detonation::NONE;
    // It explodes, without a blast, on whatever it touches.
    block.shot.hits = layer_bit(Layer::LANDSCAPE);
    block.fuse_left_ms = DRONE_FALLS_MS;
    entity.gravity_scale = Fixed::from_int(1);
    entity.speed_y = std::min(entity.speed_y, Fixed::from_raw(-FALL_HOP));
    entity.resting = std::min(entity.resting, 0);
    set_shot_state(entity, ProjectileState::FLYING);
    queue_bt_sound(delivery, entity, ids::BtSound::BATTERY_ZAP);
}

void drone_crashes(const Projectile& projectile, MatchDelivery& delivery) {
    const EntityBlock& entity = projectile.entity.block;
    throw_rings(delivery, BlastKind::PLAIN, entity.x, entity.y, CRASH_SMOKE);
    queue_sound_at(delivery, entity, ids::EffectSample::MINE_DUD, CRASH_SOUND_PRIORITY);
}

void push_drone(Projectile& projectile, std::int32_t way) {
    EntityBlock& entity = projectile.entity.block;
    entity.speed_x = Fixed::from_raw(std::clamp(
        math::wrapping_add(entity.speed_x.raw(), math::wrapping_mul(way, PUSH_ACROSS)), -MOST_ACROSS, MOST_ACROSS));
    projectile.block.direction = way;
    entity.resting = std::min(entity.resting, 0);
}

void lift_drone(Projectile& projectile) {
    EntityBlock& entity = projectile.entity.block;
    entity.speed_y = Fixed::from_raw(std::max(math::wrapping_sub(entity.speed_y.raw(), LIFT), -MOST_UP));
    entity.resting = std::min(entity.resting, 0);
}

}  // namespace wh::sim
