// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/worms_at_hand.hh>

#include <worms/worm.hh>

#include <wh/sim/state/worm_state.hh>

#include <algorithm>
#include <array>
#include <cstdint>
#include <variant>

namespace wh::sim {

bool in_play(const Worm& worm) {
    constexpr std::array GONE_STATES{WormState::AWAITING_SPAWN, WormState::FALLEN,   WormState::OFF_SIDE,
                                     WormState::LANDED_DEAD,    WormState::DROWNING, WormState::DEAD};
    return !std::ranges::contains(GONE_STATES, worm_state_of(worm.entity.block));
}

std::vector<ObjectId> worms_in_play(const MatchState& match) {
    std::vector<ObjectId> worms;
    for (const auto& node : match.objects) {
        const auto* const worm = std::get_if<Worm>(&node.kind);
        if (worm != nullptr && !node.removed && in_play(*worm)) {
            worms.push_back(node.id);
        }
    }

    return worms;
}

bool touches_worm(const MatchState& match, const Projectile& shot) {
    // How far apart in pixels the two may be, across and down.
    constexpr std::int32_t ACROSS = 10;
    constexpr std::int32_t DOWN = 14;
    const EntityBlock& at = shot.entity.block;
    const LaunchParams& launch = shot.block.launch;
    return std::ranges::any_of(worms_in_play(match), [&](ObjectId id) {
        const Worm& worm = match.objects.get<Worm>(id);
        const bool own = static_cast<std::int32_t>(worm.block.team) == launch.team &&
                         static_cast<std::int32_t>(worm.block.slot) == launch.worm;
        const std::int32_t dx = worm.entity.block.x.whole() - at.x.whole();
        const std::int32_t dy = worm.entity.block.y.whole() - at.y.whole();
        return !own && dx >= -ACROSS && dx <= ACROSS && dy >= -DOWN && dy <= DOWN;
    });
}

std::vector<const Projectile*> shots_that(const MatchState& match, Flight flight) {
    std::vector<const Projectile*> shots;
    for (const auto& node : match.objects) {
        const auto* const shot = std::get_if<Projectile>(&node.kind);
        if (shot != nullptr && !node.removed && shot->block.shot.flight == flight) {
            shots.push_back(shot);
        }
    }

    return shots;
}

}  // namespace wh::sim
