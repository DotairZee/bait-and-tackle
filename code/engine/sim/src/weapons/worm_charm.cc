// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/worm_charm.hh>

#include <manager/turn.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/worms_at_hand.hh>
#include <worms/worm.hh>
#include <worms/worm_actions.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/manager.hh>

#include <algorithm>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace wh::sim {

namespace {

// The bounce setting's high end, 60 percent, makes it unlucky.
constexpr std::int32_t UNLUCKY_BOUNCE = 60;

bool in_reach(const EntityBlock& charm, const EntityBlock& worm) {
    const std::int64_t dx = std::int64_t{worm.x.whole()} - charm.x.whole();
    const std::int64_t dy = std::int64_t{worm.y.whole()} - charm.y.whole();
    return (dx * dx) + (dy * dy) <= std::int64_t{CHARM_REACH} * CHARM_REACH;
}

// A worm of the turn's gains or loses its point; the last one it keeps.
void bring_luck(Worm& worm, std::int32_t luck, MatchDelivery& delivery) {
    WormRecord& record = record_of(delivery.context(), worm);
    if (record.health <= 0) {
        return;
    }

    if (luck > 0) {
        record.health = std::max(record.health, std::min(record.health + CHARM_HEALTH, CHARM_MOST_HEALTH));
    } else if (record.health > CHARM_HEALTH) {
        spend_health(worm, CHARM_HEALTH, false, 1, delivery);
    }
}

}  // namespace

void hang_charm(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    block.direction = block.launch.bounce == UNLUCKY_BOUNCE ? -1 : 1;
    block.shot.sprite = std::to_underlying(block.direction > 0 ? ids::BtSprite::CHARM_GOOD : ids::BtSprite::CHARM_EVIL);
    block.heading = coming_turn(delivery.context());
    block.fuse_left_ms = CHARM_STRENGTH;
    stay_as(projectile, Flight::CHARM_STANDING, delivery);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::CHARM);
}

bool charm_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    const std::int32_t turn = coming_turn(match);
    if (projectile.block.heading == turn) {
        return true;
    }

    projectile.block.heading = turn;
    const std::int32_t luck = projectile.block.direction;
    const EntityBlock charm = projectile.entity.block;
    for (const ObjectId id : worms_in_play(match)) {
        if (!in_reach(charm, match.objects.get<Worm>(id).entity.block)) {
            continue;
        }

        delivery.call(id, [luck](auto& object, MatchDelivery& own) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                bring_luck(object, luck, own);
            }
        });
    }

    return true;
}

std::int32_t charmed_hit(const MatchState& match, std::int32_t hit) {
    if (!match.setup.bt.on || hit <= 0) {
        return hit;
    }

    const ManagerTurnBlock& turn = match.objects.get<Manager>(match.objects.root()).turn;
    const ObjectId active = turn.team != 0 ? find_worm(match.objects, static_cast<std::int32_t>(turn.team),
                                                       static_cast<std::int32_t>(turn.worm))
                                           : NO_OBJECT;
    if (active == NO_OBJECT) {
        return hit;
    }

    const EntityBlock& worm = match.objects.get<Worm>(active).entity.block;
    std::int32_t luck = 0;
    for (const Projectile* const charm : shots_that(match, Flight::CHARM_STANDING)) {
        if (in_reach(charm->entity.block, worm)) {
            luck += charm->block.direction;
        }
    }

    // Two of a kind bring no more than one.
    const std::int32_t change = std::clamp(luck, -1, 1) * CHARM_DAMAGE;
    return std::max(math::wrapping_add(hit, change), 1);
}

}  // namespace wh::sim
