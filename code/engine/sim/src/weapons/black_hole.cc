// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Black Hole Grenade: the vortex its container opens
// (weapons/black_hole.hh).
#include <weapons/black_hole.hh>

#include <match/countdowns.hh>
#include <match/send.hh>
#include <objects/crate.hh>
#include <objects/fire.hh>
#include <objects/gravestone.hh>
#include <objects/mine.hh>
#include <objects/oil_drum.hh>
#include <objects/vehicle.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/sentry_gun.hh>
#include <world/entities.hh>
#include <world/explosions.hh>
#include <worms/worm.hh>
#include <worms/worm_actions.hh>

#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/blast_message.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/state/fire.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/sentry_state.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <variant>
#include <vector>

namespace wh::sim {

namespace {

// What the vortex pulls in.
enum class Pulled : std::uint8_t {
    WORM,
    MINE,
    OIL_DRUM,
    VEHICLE,
    CRATE,
    GRAVESTONE,
    FIRE,
    // A standing Sentry Gun: the vortex switches it off and pulls it in.
    SENTRY_GUN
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

// No team has its turn: one turn has ended and the next has not started.
bool between_turns(const MatchState& match) { return match.objects.get<Manager>(match.objects.root()).turn.team == 0; }

std::optional<Pulled> pulled_kind(const MatchState& match, ObjectId id) {
    switch (kind_tag_of(match, id).value_or(KindTag::PROJECTILE)) {
    case KindTag::WORM:
        return Pulled::WORM;
    case KindTag::MINE:
        return Pulled::MINE;
    case KindTag::OIL_DRUM:
        return Pulled::OIL_DRUM;
    case KindTag::VEHICLE:
        return Pulled::VEHICLE;
    case KindTag::CRATE:
        return Pulled::CRATE;
    case KindTag::GRAVESTONE:
        return Pulled::GRAVESTONE;
    case KindTag::PROJECTILE: {
        const auto* const node = match.objects.find(id);
        const auto* const gun = node == nullptr ? nullptr : std::get_if<Projectile>(&node->kind);
        if (gun != nullptr && gun->block.shot.flight == Flight::SENTRY_ARMED) {
            return Pulled::SENTRY_GUN;
        }

        return std::nullopt;
    }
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

// Whether what reaches the middle is still there to swallow: a worm already
// on its way out, or a gun already taken down, is left be.
bool still_there(const MatchState& match, const Caught& caught) {
    switch (caught.kind) {
    case Pulled::WORM:
        return !std::ranges::contains(GONE_STATES, worm_state_of(entity_of(match, caught.id)->block));
    case Pulled::SENTRY_GUN:
        return sentry_mode(match.objects.get<Projectile>(caught.id).block) != SentryMode::TAKEN_DOWN;
    default:
        return true;
    }
}

// What reaches the middle is gone: a worm as one gone off the map's side,
// its health spent at once as a drowning worm's is, so its team never
// chooses it again; a mine, a drum or a crate without a blast; a fire put
// out.
void swallow(const Caught& caught, MatchDelivery& delivery) {
    if (caught.kind == Pulled::FIRE) {
        put_out_fire(delivery.context(), caught.id);
        return;
    }

    delivery.call(caught.id, [](auto& object, MatchDelivery& own) {
        using Object = std::remove_cvref_t<decltype(object)>;
        if constexpr (std::is_same_v<Object, Worm>) {
            // A worm with no health left loses none.
            spend_health(object, record_of(own.context(), object).health, true, 1, own);

            set_state(object, WormState::OFF_SIDE, own);
        } else if constexpr (std::is_same_v<Object, Mine>) {
            destroy_mine(own, own.self());
        } else if constexpr (std::is_same_v<Object, OilDrum>) {
            swallow_oil_drum(object, own);
        } else if constexpr (std::is_same_v<Object, Vehicle>) {
            swallow_vehicle(object, own);
        } else if constexpr (std::is_same_v<Object, Crate>) {
            remove_crate(own, own.self());
        } else if constexpr (std::is_same_v<Object, Gravestone>) {
            swallow_gravestone(own, own.self());
        } else if constexpr (std::is_same_v<Object, Projectile>) {
            swallow_sentry_gun(object);
        }
    });
}

// The rest are pulled toward the middle: a worm as a prod pushes it, without
// harm, which lifts it off the ground; a fire drifts faster toward it; the
// others are nudged, which sets off none of them.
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

    if (caught.kind == Pulled::FIRE) {
        FireBlock& fire = delivery.context().objects.get<Fire>(caught.id).block;
        fire.speed_x = math::Fixed::from_raw(math::wrapping_add(fire.speed_x.raw(), dx));
        fire.speed_y = math::Fixed::from_raw(math::wrapping_add(fire.speed_y.raw(), dy));
        return;
    }

    delivery.call(caught.id, [](auto& object, MatchDelivery& own) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Projectile>) {
            switch_off_sentry_gun(object, own);
        }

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

    for (const auto& node : match.objects) {
        const auto* const fire = std::get_if<Fire>(&node.kind);
        if (fire == nullptr || node.removed) {
            continue;
        }

        const std::int64_t dx = std::int64_t{hole.x.whole()} - fire->block.x.whole();
        const std::int64_t dy = std::int64_t{hole.y.whole()} - fire->block.y.whole();
        if ((dx * dx) + (dy * dy) <= reach * reach) {
            in_reach.push_back({.id = node.id, .kind = Pulled::FIRE, .dx = dx, .dy = dy});
        }
    }

    constexpr std::int64_t SWALLOWED = std::int64_t{BLACK_HOLE_SWALLOW} * BLACK_HOLE_SWALLOW;
    for (const Caught& caught : in_reach) {
        if ((caught.dx * caught.dx) + (caught.dy * caught.dy) <= SWALLOWED) {
            if (still_there(match, caught)) {
                queue_bt_sound(delivery, hole, ids::BtSound::BLACK_HOLE_SWALLOW);
                swallow(caught, delivery);
            }
        } else {
            tug(projectile, caught, delivery);
        }
    }
}

// A fifth vortex closes the one open longest: its health is gone, and it
// closes at its next frame.
void make_room(const Projectile& opening, MatchState& match) {
    ProjectileBlock* oldest = nullptr;
    std::int32_t open = 0;
    for (auto& node : match.objects) {
        auto* const other = std::get_if<Projectile>(&node.kind);
        if (other == nullptr || other == &opening || node.removed ||
            other->block.shot.flight != Flight::BLACK_HOLE_OPEN || other->block.fuse_left_ms <= 0) {
            continue;
        }

        ++open;
        if (oldest == nullptr || other->block.dig_time < oldest->dig_time) {
            oldest = &other->block;
        }
    }

    if (open >= BLACK_HOLE_MOST_OPEN) {
        oldest->fuse_left_ms = 0;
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
    block.fuse_left_ms = BLACK_HOLE_HEALTH;
    hold_still(projectile.entity.block);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::BLACK_HOLE_OPEN);
    start_flight_sound(delivery, projectile.entity.block, bt_looping_sound_id(ids::BtSound::BLACK_HOLE_HUM));
    make_room(projectile, delivery.context());

    if (block.launch.team != 0) {
        send_manager(delivery, ProjectileGone{.team = block.launch.team});
    }
}

void black_hole_blasted(Projectile& projectile, const Message& message, MatchDelivery& delivery) {
    const auto blast = decode<Explosion>(message);
    // The blast's push is undone at its next frame, which holds it still.
    const std::int32_t hit =
        blast_push(delivery, projectile.entity, blast.push_percent, blast.strength, blast.x, blast.y);
    projectile.block.fuse_left_ms = math::wrapping_sub(projectile.block.fuse_left_ms, hit);
}

bool black_hole_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    hold_still(projectile.entity.block);
    const std::int32_t turn = turn_number(delivery.context());
    const std::int32_t age = math::wrapping_sub(turn, block.dig_time);
    if (age >= BLACK_HOLE_TURNS || block.fuse_left_ms <= 0) {
        // Its team heard it was gone when it opened.
        block.launch.team = 0;
        queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::BLACK_HOLE_CLOSE);
        return false;
    }

    // It pulls as it opens, and again once each turn ends, before the next
    // team has its turn: heading keeps the turn it last pulled for, and the
    // pull after a turn is for the turn that follows. It hums while it pulls,
    // and the next turn waits for it, so a worm it takes is gone before the
    // next team chooses its worm.
    MatchState& match = delivery.context();
    const std::int32_t next = between_turns(match) ? math::wrapping_add(turn, 1) : turn;
    if (next != block.heading && math::wrapping_sub(next, block.dig_time) < BLACK_HOLE_TURNS) {
        block.heading = next;
        block.dig_frames = BLACK_HOLE_PULL_FRAMES;
        start_flight_sound(delivery, projectile.entity.block, bt_looping_sound_id(ids::BtSound::BLACK_HOLE_HUM));
    }

    if (block.dig_frames == 0) {
        return true;
    }

    --block.dig_frames;
    keep_physics_running(match);
    pull(projectile, math::wrapping_sub(block.heading, block.dig_time), delivery);
    if (block.dig_frames == 0) {
        stop_flight_sound(delivery);
    }

    return true;
}

}  // namespace wh::sim
