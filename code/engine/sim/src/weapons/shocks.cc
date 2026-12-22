// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/shocks.hh>

#include <match/send.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/shown.hh>
#include <weapons/worms_at_hand.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace wh::sim {

namespace {

// A shocked worm hops.
constexpr std::int32_t HOP = -0x18000;

struct Near {
    ObjectId worm = NO_OBJECT;
    std::int64_t square = 0;
};

}  // namespace

void shock_near(MatchDelivery& delivery, math::Fixed x, math::Fixed y, std::int32_t team) {
    MatchState& match = delivery.context();
    std::vector<Near> near;
    for (const ObjectId id : worms_in_play(match)) {
        const EntityBlock& worm = match.objects.get<Worm>(id).entity.block;
        const std::int64_t dx = std::int64_t{worm.x.whole()} - x.whole();
        const std::int64_t dy = std::int64_t{worm.y.whole()} - y.whole();
        const std::int64_t square = (dx * dx) + (dy * dy);
        if (square <= std::int64_t{SHEEP_SHOCK_REACH} * SHEEP_SHOCK_REACH) {
            near.push_back({.worm = id, .square = square});
        }
    }

    // Of two as near, the first of the match's objects.
    std::ranges::stable_sort(near, {}, &Near::square);
    const std::size_t shocks = std::min(near.size(), SHEEP_SHOCKS.size());
    for (std::size_t shock = 0; shock < shocks; ++shock) {
        const ObjectId id = near[shock].worm;
        const EntityBlock worm = match.objects.get<Worm>(id).entity.block;
        show_for_a_moment(delivery, ids::BtSprite::SPARK, {.x = x, .y = y}, {.x = worm.x, .y = worm.y});
        queue_bt_sound(delivery, worm, ids::BtSound::BATTERY_ZAP);
        send_to(delivery, id,
                Push{.kind = PushKind::DRAGON_BALL,
                     .x = x,
                     .y = y,
                     .dx = 0,
                     .dy = HOP,
                     .damage = SHEEP_SHOCKS.at(shock),
                     .team = team});
    }
}

}  // namespace wh::sim
