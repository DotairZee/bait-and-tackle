// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/lash.hh>

#include <manager/turn.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/struck_worms.hh>
#include <weapons/weapon_settings.hh>
#include <weapons/worms_at_hand.hh>
#include <world/line.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t LASH_FRAMES = LICKS * LICK_FRAMES;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;
// It throws a worm along the aim at this many pixels a frame.
constexpr std::int32_t LASH_PUSH = 2;
// The first stinger falls this far along the tail, and the others as far
// apart.
constexpr std::int32_t STINGER_GAP = TAIL_REACH / STINGERS;

// Whether the worm is not among them yet; it is after this.
bool first_time(const Struck& struck, const WormBlock& worm) {
    if (has_struck(struck, worm)) {
        return false;
    }

    note_struck(struck, worm);
    return true;
}

// Along the aim: its unit, which the shot keeps as its speed, and how far it
// goes until the land.
void set_out(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    Fixed dx = block.launch.speed_x;
    Fixed dy = block.launch.speed_y;
    math::normalize(dx, dy, match.settings.logic_version);
    const std::int32_t reach = is_tail(block) ? TAIL_REACH : LICK_REACH;
    const std::int32_t land = cast_ray(match, entity.x.raw(), entity.y.raw(), dx.raw(), dy.raw(), reach);
    block.heading = land >= 0 ? land : reach;
    block.dig_x = entity.x + Fixed::from_raw(math::wrapping_mul(dx.raw(), block.heading));
    block.dig_y = entity.y + Fixed::from_raw(math::wrapping_mul(dy.raw(), block.heading));
    block.launch.speed_x = dx;
    block.launch.speed_y = dy;
    forget_struck(struck_once(block));
    forget_struck(struck_twice(block));
}

bool in_the_way(const Projectile& projectile, const EntityBlock& worm) {
    const ProjectileBlock& block = projectile.block;
    const EntityBlock& from = projectile.entity.block;
    const std::int64_t off_x = std::int64_t{worm.x.whole()} - from.x.whole();
    const std::int64_t off_y = std::int64_t{worm.y.whole()} - from.y.whole();
    const std::int64_t dx = block.launch.speed_x.raw();
    const std::int64_t dy = block.launch.speed_y.raw();
    const std::int64_t along = ((off_x * dx) + (off_y * dy)) >> 16;
    const std::int64_t aside = ((off_x * dy) - (off_y * dx)) >> 16;
    return along > 0 && along <= block.heading + LICK_WIDTH && (aside < 0 ? -aside : aside) <= LICK_WIDTH;
}

void lick(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    for (const ObjectId id : worms_in_play(match)) {
        const Worm& worm = match.objects.get<Worm>(id);
        const bool own = static_cast<std::int32_t>(worm.block.team) == block.launch.team &&
                         static_cast<std::int32_t>(worm.block.slot) == block.launch.worm;
        if (own || !in_the_way(projectile, worm.entity.block)) {
            continue;
        }

        if (!first_time(struck_once(block), worm.block) && !first_time(struck_twice(block), worm.block)) {
            continue;
        }

        send_to(delivery, id,
                Push{.kind = PushKind::DRAGON_BALL,
                     .x = projectile.entity.block.x,
                     .y = projectile.entity.block.y,
                     .dx = math::wrapping_mul(LASH_PUSH, block.launch.speed_x.raw()),
                     .dy = math::wrapping_mul(LASH_PUSH, block.launch.speed_y.raw()),
                     .damage = LICK_DAMAGE,
                     .team = block.launch.team});
    }
}

// The tail lets its stingers fall along its way, the farthest first.
void leave_stingers(const Projectile& projectile, MatchDelivery& delivery) {
    const ProjectileBlock& block = projectile.block;
    ShotSet stinger{};
    stinger.shape = block.shape;
    stinger.first_shot = block.second_shot;
    LaunchParams launch = block.launch;
    launch.speed_x = {};
    launch.speed_y = {};
    const ObjectId owner = find_registered(delivery.context().objects, 0, RegistryKind::LAUNCHER);
    for (std::int32_t left = STINGERS; left > 0; --left) {
        const std::int32_t along = left * STINGER_GAP;
        if (along > block.heading) {
            continue;
        }

        launch.x = projectile.entity.block.x + Fixed::from_raw(math::wrapping_mul(block.launch.speed_x.raw(), along));
        launch.y = projectile.entity.block.y + Fixed::from_raw(math::wrapping_mul(block.launch.speed_y.raw(), along));
        drop_projectile(delivery, owner, stinger, launch);
    }
}

}  // namespace

bool is_tail(const ProjectileBlock& block) { return block.second_shot.flight == Flight::STINGER; }

// The tongue goes in and out with every lick; the tail goes out once and
// comes back.
std::int32_t lash_out(const ProjectileBlock& block) {
    const std::int32_t length = is_tail(block) ? LASH_FRAMES : LICK_FRAMES;
    const std::int32_t at = block.dig_time % length;
    const std::int32_t half = std::max(length / 2, 1);
    const std::int32_t out = at <= half ? at : length - at;
    return std::min(out * LASH_WHOLE / half, LASH_WHOLE);
}

bool lash_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (block.dig_time == 0) {
        set_out(projectile, delivery);
    }

    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(delivery.context(), HELD_PHYSICS_FRAMES);
    ++block.dig_time;
    if (is_tail(block)) {
        if (block.dig_time == LASH_FRAMES / 2) {
            leave_stingers(projectile, delivery);
        }
    } else if (block.dig_time % LICK_FRAMES == LICK_FRAMES / 2) {
        lick(projectile, delivery);
    }

    return block.dig_time < LASH_FRAMES;
}

void stick_stinger(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.fuse_left_ms = 1;
    forget_struck(struck_once(projectile.block));
    stay_as(projectile, Flight::STINGER_SET, delivery);
}

bool stinger_frame(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    const EntityBlock& at = projectile.entity.block;
    if (at.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    for (const ObjectId id : worms_in_play(match)) {
        const Worm& worm = match.objects.get<Worm>(id);
        const std::int64_t dx = std::int64_t{worm.entity.block.x.whole()} - at.x.whole();
        const std::int64_t dy = std::int64_t{worm.entity.block.y.whole()} - at.y.whole();
        if ((dx * dx) + (dy * dy) > std::int64_t{STINGER_REACH} * STINGER_REACH ||
            !first_time(struck_once(block), worm.block)) {
            continue;
        }

        queue_bt_sound(delivery, at, ids::BtSound::STING);
        send_to(delivery, id,
                Push{.kind = PushKind::DRAGON_BALL,
                     .x = at.x,
                     .y = at.y,
                     .dx = 0,
                     .dy = -Fixed::ONE_RAW,
                     .damage = STINGER_DAMAGE,
                     .team = block.dig_time});
    }

    return true;
}

}  // namespace wh::sim
