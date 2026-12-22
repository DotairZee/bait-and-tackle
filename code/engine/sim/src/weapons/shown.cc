// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/shown.hh>

#include <match/registry.hh>
#include <weapons/projectile.hh>
#include <weapons/weapon_settings.hh>

#include <utility>

namespace wh::sim {

void show_for_a_moment(MatchDelivery& delivery, ids::BtSprite sprite, const ShownAt& from, const ShownAt& to) {
    ShotSet shots{};
    shots.first_shot.flight = Flight::SHOWN;
    shots.first_shot.sprite = std::to_underlying(sprite);
    shots.first_shot.fuse_ms = SHOWN_FRAMES;
    LaunchParams launch{};
    launch.x = from.x;
    launch.y = from.y;
    launch.target_x = to.x;
    launch.target_y = to.y;
    drop_projectile(delivery, find_registered(delivery.context().objects, 0, RegistryKind::LAUNCHER), shots, launch);
}

bool shown_frame(Projectile& projectile) {
    projectile.entity.block.settle_hold = 1;
    return ++projectile.block.dig_time < SHOWN_FRAMES;
}

}  // namespace wh::sim
