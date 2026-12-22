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
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;

// The tongue goes out while it leaves its blobs and comes back faster; the tail
// goes out and back in the same time.
constexpr std::int32_t TONGUE_OUT_FRAMES = LICK_BLOBS * LICK_BLOB_FRAMES;
constexpr std::int32_t TONGUE_BACK_FRAMES = 10;
constexpr std::int32_t TAIL_FRAMES = 40;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;
// The blobs lie this far apart, in pixels.
constexpr std::int32_t LICK_GAP = LICK_REACH / LICK_BLOBS;
// One at the land is left this far short of it, to have room to fall.
constexpr std::int32_t BLOB_HALF = 5;
// A sting throws a worm up at this many pixels a frame.
constexpr std::int32_t STING_LIFT = 2;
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

// From where it was launched, not from where its first step took it. Along the
// aim: its unit, which the shot keeps as its speed, and how far it goes until
// the land.
void set_out(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    entity.x = block.launch.x;
    entity.y = block.launch.y;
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
}

// The tongue leaves the next of its blobs at its end, which falls and sticks to
// the land below.
void leave_blob(const Projectile& projectile, std::int32_t index, MatchDelivery& delivery) {
    const ProjectileBlock& block = projectile.block;
    // Where the land cut the tongue short, those that would lie past it are not
    // left.
    if (LICK_GAP * index >= block.heading) {
        return;
    }

    const std::int32_t room = block.heading < LICK_REACH ? std::max(block.heading - BLOB_HALF, 0) : LICK_REACH;
    const std::int32_t along = std::min(LICK_GAP * (index + 1), room);
    ShotSet blob{};
    blob.shape = block.shape;
    blob.first_shot = block.second_shot;
    blob.first_shot.fuse_ms = LICK_BLOB_FUSE_MS + (index * LICK_BLOB_GAP_MS);
    LaunchParams launch = block.launch;
    launch.speed_x = {};
    launch.speed_y = {};
    launch.x = projectile.entity.block.x + Fixed::from_raw(math::wrapping_mul(block.launch.speed_x.raw(), along));
    launch.y = projectile.entity.block.y + Fixed::from_raw(math::wrapping_mul(block.launch.speed_y.raw(), along));
    drop_projectile(delivery, find_registered(delivery.context().objects, 0, RegistryKind::LAUNCHER), blob, launch);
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

std::int32_t lash_out(const ProjectileBlock& block) {
    const std::int32_t out = is_tail(block) ? TAIL_FRAMES / 2 : TONGUE_OUT_FRAMES;
    const std::int32_t back = is_tail(block) ? TAIL_FRAMES / 2 : TONGUE_BACK_FRAMES;
    const std::int32_t at = std::clamp(block.dig_time, 0, out + back);
    return at <= out ? at * LASH_WHOLE / out : (out + back - at) * LASH_WHOLE / back;
}

bool lash_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (block.dig_time == 0) {
        set_out(projectile, delivery);
        if (!is_tail(block)) {
            delivery.context().bt.licked = {};
        }
    }

    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(delivery.context(), HELD_PHYSICS_FRAMES);
    ++block.dig_time;
    if (is_tail(block)) {
        if (block.dig_time == TAIL_FRAMES / 2) {
            leave_stingers(projectile, delivery);
        }

        return block.dig_time < TAIL_FRAMES;
    }

    if (block.dig_time % LICK_BLOB_FRAMES == 0 && block.dig_time <= TONGUE_OUT_FRAMES) {
        leave_blob(projectile, (block.dig_time / LICK_BLOB_FRAMES) - 1, delivery);
    }

    return block.dig_time < TONGUE_OUT_FRAMES + TONGUE_BACK_FRAMES;
}

bool is_lick_blob(const ShotConfig& shot) {
    return shot.flight == Flight::STICKY && shot.sprite == std::to_underlying(ids::BtSprite::LICK_BLOB);
}

std::int32_t licked_hit(MatchState& match, const WormBlock& worm, std::int32_t hit) {
    if (!match.bt.lick_bursts) {
        return hit;
    }

    std::uint8_t& taken = match.bt.licked.at(worm.team - 1).at(worm.slot - 1);
    const std::int32_t left = std::clamp(hit, 0, LICK_MOST - taken);
    taken = static_cast<std::uint8_t>(taken + left);
    return left;
}

void stick_stinger(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.fuse_left_ms = 1;
    projectile.block.surfaced = STINGER_ARMS_FRAMES;
    projectile.block.dig_frames = 0;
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
    block.dig_frames = std::max(block.dig_frames - 1, 0);
    if (block.surfaced > 0) {
        --block.surfaced;
        return true;
    }

    for (const ObjectId id : worms_in_play(match)) {
        const Worm& worm = match.objects.get<Worm>(id);
        const std::int64_t dx = std::int64_t{worm.entity.block.x.whole()} - at.x.whole();
        const std::int64_t dy = std::int64_t{worm.entity.block.y.whole()} - at.y.whole();
        if ((dx * dx) + (dy * dy) > std::int64_t{STINGER_REACH} * STINGER_REACH ||
            !first_time(struck_once(block), worm.block)) {
            continue;
        }

        block.dig_frames = STING_FRAMES;
        queue_bt_sound(delivery, at, ids::BtSound::STING);
        send_to(delivery, id,
                Push{.kind = PushKind::DRAGON_BALL,
                     .x = at.x,
                     .y = at.y,
                     .dx = 0,
                     .dy = -Fixed::from_int(STING_LIFT).raw(),
                     .damage = STINGER_DAMAGE,
                     .team = block.dig_time});
    }

    return true;
}

}  // namespace wh::sim
