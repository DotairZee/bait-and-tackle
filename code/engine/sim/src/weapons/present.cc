// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/present.hh>

#include <match/countdowns.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/wrapping.hh>

#include <algorithm>
#include <cstdint>

namespace wh::sim {

namespace {

constexpr std::int32_t MS_A_TURN = 1000;

// The turns its worm's fuse setting gave it, a second for each.
std::int32_t turns_of(const ProjectileBlock& block) {
    return std::clamp(block.launch.fuse_ms / MS_A_TURN, 1, PRESENT_MOST_TURNS);
}

}  // namespace

void leave_present(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.heading = math::wrapping_add(turn_number(delivery.context()), turns_of(projectile.block));
    projectile.block.fuse_left_ms = turns_of(projectile.block) * MS_A_TURN;
    projectile.block.shot.fuse_shown_ms = (PRESENT_MOST_TURNS + 1) * MS_A_TURN;
    stay_as(projectile, Flight::PRESENT_WAITING, delivery);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::PRESENT_TICK);
}

std::int32_t present_turns_left(const MatchState& match, const ProjectileBlock& block) {
    const std::int32_t left = math::wrapping_add(math::wrapping_sub(block.heading, turn_number(match)), 1);
    return std::clamp(left, 0, turns_of(block));
}

bool present_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    // Its fuse counts turns, a second for each.
    block.fuse_left_ms = present_turns_left(match, block) * MS_A_TURN;
    if (!between_turns(match) || math::wrapping_sub(coming_turn(match), block.heading) <= 0) {
        return true;
    }

    block.shot.explosion_size = PRESENT_DAMAGE + (PRESENT_DAMAGE_A_TURN * turns_of(block));
    keep_physics_running(match);
    go_off(projectile);
    return true;
}

}  // namespace wh::sim
