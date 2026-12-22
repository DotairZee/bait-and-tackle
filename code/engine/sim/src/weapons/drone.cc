// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/drone.hh>

#include <match/send.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/walking_shot.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/team_message.hh>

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
