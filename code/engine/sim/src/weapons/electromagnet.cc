// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/electromagnet.hh>

#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <world/entities.hh>
#include <world/physics.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/weapon_setting.hh>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>
#include <variant>

namespace wh::sim {

namespace {

using ObjectNode = ObjectTree<Kind>::Node;

using math::Fixed;

// The shots of metal, known by their sprites: Reloaded's list.
constexpr std::array METAL{
    std::to_underlying(ids::Sprite::MISSILE),  std::to_underlying(ids::Sprite::HMISSIL1),
    std::to_underlying(ids::Sprite::HMISSIL2), std::to_underlying(ids::Sprite::GRENADE),
    std::to_underlying(ids::Sprite::CLUSTER),  std::to_underlying(ids::Sprite::HGRENADE),
    std::to_underlying(ids::Sprite::AIRMISL),
};
constexpr std::array BT_METAL{
    std::to_underlying(ids::BtSprite::BUNKER_BUSTER),
    std::to_underlying(ids::BtSprite::SUPER_BUNKER_BUSTER),
};

// The bounce setting's high end, 60 percent, makes it push.
constexpr std::int32_t PUSHING_BOUNCE = 60;

// The metal thing the object is, if it flies free: a shot of metal, or a mine.
EntityBlock* metal_of(ObjectNode& node) {
    EntityBlock* entity = nullptr;
    if (auto* const mine = std::get_if<Mine>(&node.kind)) {
        entity = &mine->entity.block;
    } else if (auto* const shot = std::get_if<Projectile>(&node.kind)) {
        const std::int32_t sprite = shot->block.shot.sprite;
        if (std::ranges::contains(METAL, sprite) || std::ranges::contains(BT_METAL, sprite)) {
            entity = &shot->entity.block;
        }
    }

    const bool free = entity != nullptr && !node.removed && physically_active(*entity) && entity->drowned == 0 &&
                      entity->settle_hold == 0;
    return free ? entity : nullptr;
}

}  // namespace

void switch_on_magnet(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    block.direction = block.launch.bounce == PUSHING_BOUNCE ? -1 : 1;
    block.fuse_left_ms = MAGNET_HEALTH;
    stay_as(projectile, Flight::MAGNET_STANDING, delivery);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::MAGNET_ON);
}

bool magnet_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const EntityBlock& magnet = projectile.entity.block;
    if (magnet.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    for (auto& node : match.objects) {
        EntityBlock* const metal = metal_of(node);
        if (metal == nullptr) {
            continue;
        }

        const std::int64_t dx = std::int64_t{magnet.x.whole()} - metal->x.whole();
        const std::int64_t dy = std::int64_t{magnet.y.whole()} - metal->y.whole();
        const std::int64_t square = (dx * dx) + (dy * dy);
        if (square == 0 || square > std::int64_t{MAGNET_REACH} * MAGNET_REACH) {
            continue;
        }

        // The force over the distance, along the unit from the one to the
        // other: over the distance's square in all.
        const auto along = [&](std::int64_t way) {
            return static_cast<std::int32_t>(way * MAGNET_FORCE * projectile.block.direction / square);
        };
        metal->speed_x = Fixed::from_raw(math::wrapping_add(metal->speed_x.raw(), along(dx)));
        metal->speed_y = Fixed::from_raw(math::wrapping_add(metal->speed_y.raw(), along(dy)));
    }

    return true;
}

void hurt_magnet(Projectile& projectile, std::int32_t harm) {
    projectile.block.fuse_left_ms = math::wrapping_sub(projectile.block.fuse_left_ms, harm);
    if (projectile.block.fuse_left_ms <= 0) {
        go_off(projectile);
    }
}

}  // namespace wh::sim
