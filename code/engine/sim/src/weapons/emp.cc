// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/emp.hh>

#include <weapons/set_down.hh>
#include <weapons/shown.hh>
#include <world/entities.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/mine.hh>

#include <utility>
#include <variant>
#include <vector>

namespace wh::sim {

namespace {

bool runs_on_current(Flight flight) { return flight == Flight::SENTRY_ARMED || flight == Flight::MAGNET_STANDING; }

void put_out(Projectile& projectile) {
    ProjectileBlock& block = projectile.block;
    block.dig_frames = std::to_underlying(block.shot.flight);
    block.shot.flight = Flight::SWITCHED_OFF;
}

// It is a dud from now on, whether or not its fuse was running.
void put_out(Mine& mine) {
    mine.block.set_off = 0;
    mine.block.dud = 1;
    mine.block.proximity_on = 0;
    mine.block.trigger_radius = -1;
}

}  // namespace

void send_pulse(MatchDelivery& delivery, math::Fixed x, math::Fixed y, std::int32_t reach) {
    MatchState& match = delivery.context();
    std::vector<ShownAt> struck;  // a spark goes to each
    for (auto& node : match.objects) {
        const EntityBase* const entity = node.removed ? nullptr : entity_of(match, node.id);
        if (entity == nullptr) {
            continue;
        }

        const std::int64_t dx = std::int64_t{entity->block.x.whole()} - x.whole();
        const std::int64_t dy = std::int64_t{entity->block.y.whole()} - y.whole();
        if ((dx * dx) + (dy * dy) > std::int64_t{reach} * reach) {
            continue;
        }

        if (auto* const mine = std::get_if<Mine>(&node.kind)) {
            put_out(*mine);
            struck.push_back({.x = entity->block.x, .y = entity->block.y});
        } else if (auto* const shot = std::get_if<Projectile>(&node.kind);
                   shot != nullptr && runs_on_current(shot->block.shot.flight)) {
            put_out(*shot);
            struck.push_back({.x = entity->block.x, .y = entity->block.y});
        }
    }

    show_for_a_moment(delivery, ids::BtSprite::EMP_BLAST, {.x = x, .y = y}, {.x = x, .y = y}, {.frames = PULSE_FRAMES});
    for (const ShownAt& at : struck) {
        show_for_a_moment(delivery, ids::BtSprite::SPARK, {.x = x, .y = y}, at, {.frames = PULSE_FRAMES});
    }
}

bool dead_frame(Projectile& projectile, MatchDelivery& delivery) {
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(delivery.context(), projectile);
    return true;
}

void harm_dead(Projectile& projectile, std::int32_t harm) {
    projectile.block.fuse_left_ms = math::wrapping_sub(projectile.block.fuse_left_ms, harm);
    if (projectile.block.fuse_left_ms <= 0) {
        go_off(projectile);
    }
}

void wake_up(Projectile& projectile) {
    projectile.block.shot.flight = static_cast<Flight>(projectile.block.dig_frames);
    projectile.block.dig_frames = 0;
}

}  // namespace wh::sim
