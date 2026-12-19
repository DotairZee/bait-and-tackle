// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/state/bt_hazards.hh>

#include <weapons/black_hole.hh>
#include <weapons/sentry_gun.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/sentry_state.hh>

#include <algorithm>
#include <cstdint>
#include <variant>
#include <vector>

namespace wh::sim {

std::vector<BtHazard> bt_hazards(const MatchState& match) {
    std::vector<BtHazard> hazards;
    const std::int32_t turn = match.objects.get<Manager>(match.objects.root()).turn.turn_number;
    for (const auto& node : match.objects) {
        const auto* const projectile = std::get_if<Projectile>(&node.kind);
        if (projectile == nullptr || node.removed) {
            continue;
        }

        const ProjectileBlock& block = projectile->block;
        const EntityBlock& at = projectile->entity.block;
        if (block.shot.flight == Flight::BLACK_HOLE_OPEN && block.fuse_left_ms > 0) {
            // It closes once it has been open BLACK_HOLE_TURNS turns; until
            // then its pull reaches farther each turn. The turn after this
            // one's is the one it reaches farthest in.
            const std::int32_t age = math::wrapping_sub(turn, block.dig_time);
            if (age < BLACK_HOLE_TURNS) {
                const std::int32_t next = std::min(age + 1, BLACK_HOLE_TURNS - 1);
                hazards.push_back({.kind = BtHazardKind::BLACK_HOLE,
                                   .x = at.x.whole(),
                                   .y = at.y.whole(),
                                   .reach = BLACK_HOLE_REACH + (BLACK_HOLE_REACH_GROWTH * next)});
            }
        } else if (block.shot.flight == Flight::SENTRY_ARMED && sentry_mode(block) == SentryMode::GUARDING) {
            hazards.push_back({.kind = BtHazardKind::SENTRY_GUN,
                               .x = at.x.whole(),
                               .y = at.y.whole(),
                               .reach = SENTRY_RANGE,
                               .team = static_cast<std::uint32_t>(block.dig_time)});
        }
    }

    return hazards;
}

}  // namespace wh::sim
