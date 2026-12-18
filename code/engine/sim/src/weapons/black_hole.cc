// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Black Hole Grenade: the vortex its container opens
// (weapons/black_hole.hh).
#include <weapons/black_hole.hh>

#include <match/send.hh>
#include <objects/mine.hh>
#include <objects/oil_drum.hh>
#include <weapons/projectile_sound.hh>
#include <world/entities.hh>
#include <worms/worm.hh>

#include <wh/math/distance.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/state/manager.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

namespace wh::sim {

namespace {

// What the vortex pulls in.
enum class Pulled : std::uint8_t {
    WORM,
    MINE,
    OIL_DRUM
};

struct Caught {
    ObjectId id;
    Pulled kind;
    std::int64_t dx;  // whole pixels from it to the vortex's middle
    std::int64_t dy;
};

// Worms already on their way out, which the vortex leaves be.
constexpr std::array GONE_STATES{WormState::FALLEN, WormState::OFF_SIDE, WormState::LANDED_DEAD, WormState::DROWNING,
                                 WormState::DEAD};

// The match's turn count, as the manager keeps it.
std::int32_t turn_number(const MatchState& match) {
    return match.objects.get<Manager>(match.objects.root()).turn.turn_number;
}

std::optional<Pulled> pulled_kind(const MatchState& match, ObjectId id) {
    switch (kind_tag_of(match, id).value_or(KindTag::PROJECTILE)) {
    case KindTag::WORM:
        return Pulled::WORM;
    case KindTag::MINE:
        return Pulled::MINE;
    case KindTag::OIL_DRUM:
        return Pulled::OIL_DRUM;
    default:
        return std::nullopt;
    }
}

// The vortex keeps still, whatever pushes it.
void hold_still(EntityBlock& entity) {
    entity.speed_x = {};
    entity.speed_y = {};
    entity.spin = 0;
    entity.settle_hold = 1;
}

// What reaches the middle is gone: a worm as one gone off the map's side, a
// mine or a drum without a blast.
void swallow(const Caught& caught, MatchDelivery& delivery) {
    delivery.call(caught.id, [](auto& object, MatchDelivery& own) {
        using Object = std::remove_cvref_t<decltype(object)>;
        if constexpr (std::is_same_v<Object, Worm>) {
            if (!std::ranges::contains(GONE_STATES, worm_state_of(object.entity.block))) {
                set_state(object, WormState::OFF_SIDE, own);
            }
        } else if constexpr (std::is_same_v<Object, Mine>) {
            destroy_mine(own, own.self());
        } else if constexpr (std::is_same_v<Object, OilDrum>) {
            swallow_oil_drum(object, own);
        }
    });
}

// The rest are pulled toward the middle: a worm as a prod pushes it, without
// harm, which lifts it off the ground; a mine or a drum is nudged, which sets
// neither off.
void tug(const Projectile& projectile, const Caught& caught, MatchDelivery& delivery) {
    const auto length = static_cast<std::int64_t>(
        math::square_root(static_cast<std::uint64_t>(caught.dx * caught.dx + caught.dy * caught.dy)));
    const auto dx = static_cast<std::int32_t>(caught.dx * BLACK_HOLE_PULL / length);
    const auto dy = static_cast<std::int32_t>(caught.dy * BLACK_HOLE_PULL / length);
    if (caught.kind == Pulled::WORM) {
        const EntityBlock& hole = projectile.entity.block;
        send_to(delivery, caught.id,
                Push{.kind = PushKind::PROD,
                     .x = hole.x,
                     .y = hole.y,
                     .dx = dx,
                     .dy = dy,
                     .damage = 0,
                     .team = projectile.block.launch.team});
        return;
    }

    delivery.call(caught.id, [](auto& object, MatchDelivery&) {
        if constexpr (Entity<std::remove_cvref_t<decltype(object)>>) {
            object.entity.block.settle_hold = std::max(object.entity.block.settle_hold, 0);
        }
    });
    static_cast<void>(impulse(delivery, caught.id, dx, dy, 0));
}

// A frame of the pull: what is in reach, which grows with the turns, is
// found first, then pulled or swallowed.
void pull(const Projectile& projectile, std::int32_t age, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    const EntityBlock& hole = projectile.entity.block;
    const std::int64_t reach = BLACK_HOLE_REACH + (std::int64_t{BLACK_HOLE_REACH_GROWTH} * age);
    std::vector<Caught> in_reach;
    const SlotList& entities = match.world.entities;
    for (std::size_t index = 0; index < entities.size(); ++index) {
        const ObjectId id = entities[index];
        const std::optional<Pulled> kind = pulled_kind(match, id);
        if (!kind) {
            continue;
        }

        const EntityBlock& block = entity_of(match, id)->block;
        const std::int64_t dx = std::int64_t{hole.x.whole()} - block.x.whole();
        const std::int64_t dy = std::int64_t{hole.y.whole()} - block.y.whole();
        if ((dx * dx) + (dy * dy) <= reach * reach) {
            in_reach.push_back({.id = id, .kind = *kind, .dx = dx, .dy = dy});
        }
    }

    constexpr std::int64_t SWALLOWED = std::int64_t{BLACK_HOLE_SWALLOW} * BLACK_HOLE_SWALLOW;
    for (const Caught& caught : in_reach) {
        if ((caught.dx * caught.dx) + (caught.dy * caught.dy) <= SWALLOWED) {
            swallow(caught, delivery);
        } else {
            tug(projectile, caught, delivery);
        }
    }
}

}  // namespace

void open_black_hole(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    block.shot.flight = Flight::BLACK_HOLE_OPEN;
    block.shot.detonation = Detonation::NONE;
    block.dig_time = turn_number(delivery.context());
    block.heading = block.dig_time;
    block.dig_frames = BLACK_HOLE_PULL_FRAMES;
    hold_still(projectile.entity.block);
    stop_flight_sound(delivery);

    if (block.launch.team != 0) {
        send_manager(delivery, ProjectileGone{.team = block.launch.team});
    }
}

bool black_hole_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    hold_still(projectile.entity.block);
    const std::int32_t turn = turn_number(delivery.context());
    const std::int32_t age = math::wrapping_sub(turn, block.dig_time);
    if (age >= BLACK_HOLE_TURNS) {
        // Its team heard it was gone when it opened.
        block.launch.team = 0;
        return false;
    }

    if (turn != block.heading) {
        block.heading = turn;
        block.dig_frames = BLACK_HOLE_PULL_FRAMES;
    }

    if (block.dig_frames == 0) {
        return true;
    }

    --block.dig_frames;
    pull(projectile, age, delivery);
    return true;
}

}  // namespace wh::sim
