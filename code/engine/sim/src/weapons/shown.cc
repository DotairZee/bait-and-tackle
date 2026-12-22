// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/shown.hh>

#include <match/registry.hh>
#include <weapons/projectile.hh>
#include <weapons/weapon_settings.hh>

#include <wh/math/wrapping.hh>

#include <utility>

namespace wh::sim {

void show_for_a_moment(MatchDelivery& delivery, ids::BtSprite sprite, const ShownAt& from, const ShownAt& to,
                       const ShownFor& how_long) {
    ShotSet shots{};
    shots.first_shot.flight = Flight::SHOWN;
    shots.first_shot.sprite = std::to_underlying(sprite);
    shots.first_shot.fuse_ms = how_long.frames;
    LaunchParams launch{};
    launch.x = from.x;
    launch.y = from.y;
    launch.target_x = to.x;
    launch.target_y = to.y;
    launch.fuse_ms = how_long.after;
    drop_projectile(delivery, find_registered(delivery.context().objects, 0, RegistryKind::LAUNCHER), shots, launch);
}

std::int32_t shown_age(const ProjectileBlock& block) {
    return math::wrapping_sub(block.dig_time, block.launch.fuse_ms);
}

bool shown_frame(Projectile& projectile) {
    projectile.entity.block.settle_hold = 1;
    ++projectile.block.dig_time;
    return shown_age(projectile.block) < projectile.block.shot.fuse_ms;
}

}  // namespace wh::sim
