// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/teleport_bolt.hh>

#include <match/registry.hh>
#include <world/collision.hh>
#include <world/entities.hh>
#include <worms/worm_teleport.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/worm.hh>

#include <cstdint>
#include <type_traits>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t LIFT_STEP = 4;

ObjectId marksman(const MatchState& match, const ProjectileBlock& block) {
    return find_worm(match.objects, block.launch.team, block.launch.worm);
}

}  // namespace

void bolt_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    const EntityBlock& entity = projectile.entity.block;
    const ObjectId id = marksman(match, block);
    if (id == NO_OBJECT || entity.y.whole() >= match.data.frame.water_level) {
        return;
    }

    const std::uint32_t shape = entity_of(match, id)->block.shape;
    const std::uint32_t layers = match.objects.get<Worm>(id).block.probe_layers;
    // Close over the land it fits a little higher.
    for (std::int32_t lift = 0; lift <= BOLT_LIFT; lift += LIFT_STEP) {
        const Fixed y = entity.y - Fixed::from_int(lift);
        if (find_collision(match, id, entity.x, y, shape, layers) == NO_OBJECT) {
            block.surfaced = 1;
            block.dig_x = entity.x;
            block.dig_y = y;
            return;
        }
    }
}

void follow_bolt(const Projectile& projectile, MatchDelivery& delivery) {
    const ProjectileBlock& block = projectile.block;
    const ObjectId id = marksman(delivery.context(), block);
    if (id == NO_OBJECT || block.surfaced == 0) {
        return;
    }

    delivery.call(id, [&block](auto& object, MatchDelivery& own) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
            object.block.target_x = block.dig_x.raw();
            object.block.target_y = block.dig_y.raw();
            teleport(object, own);
        }
    });
}

}  // namespace wh::sim
