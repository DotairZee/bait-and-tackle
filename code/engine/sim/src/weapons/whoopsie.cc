// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/whoopsie.hh>

#include <objects/gas_cloud.hh>
#include <weapons/projectile.hh>
#include <world/physics.hh>

namespace wh::sim {

void whoopsie_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (entity.drowned != 0) {
        return;
    }

    if (!physically_active(entity)) {
        set_shot_state(entity, ProjectileState::EXPLODING);
        return;
    }

    if (++block.dig_time % WHOOPSIE_PUFF_FRAMES == 0) {
        release_gas_cloud(delivery, entity.x, entity.y, {}, {}, WHOOPSIE_POISON, block.launch.team);
    }
}

}  // namespace wh::sim
