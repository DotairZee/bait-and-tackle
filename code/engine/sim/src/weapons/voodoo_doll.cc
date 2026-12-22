// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/voodoo_doll.hh>

#include <match/registry.hh>
#include <match/send.hh>
#include <teams/team_records.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <world/entities.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_state.hh>

#include <algorithm>

namespace wh::sim {

void stand_doll(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.fuse_left_ms = VOODOO_HEALTH;
    stay_as(projectile, Flight::VOODOO_STANDING, delivery);
}

bool doll_frame(Projectile& projectile, MatchDelivery& delivery) {
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(delivery.context(), projectile);
    return true;
}

void harm_doll(Projectile& projectile, std::int32_t harm, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    const std::int32_t felt = std::min(harm, block.fuse_left_ms);
    if (felt <= 0) {
        return;
    }

    block.fuse_left_ms = math::wrapping_sub(block.fuse_left_ms, felt);
    if (block.fuse_left_ms == 0) {
        go_off(projectile);
    }

    const ManagerTurnBlock& turn = match.objects.get<Manager>(match.objects.root()).turn;
    const std::int32_t owner = block.dig_time;
    if (turn.team == 0 || owner == 0 ||
        alliance_of(match, turn.team) == alliance_of(match, static_cast<std::uint32_t>(owner))) {
        return;
    }

    const ObjectId enemy =
        find_worm(match.objects, static_cast<std::int32_t>(turn.team), static_cast<std::int32_t>(turn.worm));
    if (enemy == NO_OBJECT) {
        return;
    }

    const EntityBlock& at = entity_of(match, enemy)->block;
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::VOODOO_PIN);
    send_to(delivery, enemy,
            Push{.kind = PushKind::DRAGON_BALL, .x = at.x, .y = at.y, .dx = 0, .dy = 0, .damage = felt, .team = owner});
}

}  // namespace wh::sim
