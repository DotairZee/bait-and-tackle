// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Sentry Gun: the gun that stands guard once set down
// (weapons/sentry_gun.hh).
#include <weapons/sentry_gun.hh>

#include <match/draws.hh>
#include <match/send.hh>
#include <teams/team_records.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <world/explosions.hh>
#include <world/line.hh>
#include <worms/worm.hh>

#include <wh/math/angle.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/blast_message.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/state/manager.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

namespace wh::sim {

namespace {

using math::Fixed;

// Worms already on their way out, which it leaves be.
constexpr std::array GONE_STATES{WormState::AWAITING_SPAWN, WormState::FALLEN,   WormState::OFF_SIDE,
                                 WormState::LANDED_DEAD,    WormState::DROWNING, WormState::DEAD};

// What a worm does that it sees as moving, besides having a speed.
constexpr std::array MOVING_STATES{WormState::WALKING,        WormState::NINJA_ROPE, WormState::BUNGEE,
                                   WormState::PARACHUTE,      WormState::JET_PACK,   WormState::BLOW_TORCH,
                                   WormState::PNEUMATIC_DRILL};

// The match's turn count, as the manager keeps it.
std::int32_t turn_number(const MatchState& match) {
    return match.objects.get<Manager>(match.objects.root()).turn.turn_number;
}

void set_mode(ProjectileBlock& block, SentryMode mode) { block.homing_speed_y = std::to_underlying(mode); }

ObjectId target_of(const ProjectileBlock& block) { return ObjectId{static_cast<std::uint32_t>(block.homing_speed_x)}; }

void set_target(ProjectileBlock& block, ObjectId target) {
    block.homing_speed_x = static_cast<std::int32_t>(target.value);
}

// Where its gun is, in whole pixels.
struct Muzzle {
    std::int32_t x;
    std::int32_t y;
};

Muzzle muzzle_of(const Projectile& projectile) {
    const EntityBlock& entity = projectile.entity.block;
    return {.x = entity.x.whole(), .y = entity.y.whole() - SENTRY_GUN_HEIGHT};
}

// A worm still in play that is not on its team's side. One set down by no
// team guards against every worm.
bool enemy(const MatchState& match, const Projectile& projectile, ObjectId id) {
    if (kind_tag_of(match, id) != KindTag::WORM) {
        return false;
    }

    const Worm& worm = match.objects.get<Worm>(id);
    if (std::ranges::contains(GONE_STATES, worm_state_of(worm.entity.block))) {
        return false;
    }

    const auto owner = static_cast<std::uint32_t>(projectile.block.dig_time);
    return owner == 0 || alliance_of(match, worm.block.team) != alliance_of(match, owner);
}

bool moving(const MatchState& match, ObjectId id) {
    const EntityBlock& entity = entity_of(match, id)->block;
    return entity.speed_x != Fixed{} || entity.speed_y != Fixed{} ||
           std::ranges::contains(MOVING_STATES, worm_state_of(entity));
}

// The worm's distance in pixels when it is in range with nothing of the
// landscape between it and the gun.
std::optional<std::int32_t> in_sight(const MatchState& match, const Projectile& projectile, ObjectId id) {
    const Muzzle muzzle = muzzle_of(projectile);
    const EntityBlock& entity = entity_of(match, id)->block;
    Fixed dx = Fixed::from_int(math::wrapping_sub(entity.x.whole(), muzzle.x));
    Fixed dy = Fixed::from_int(math::wrapping_sub(entity.y.whole(), muzzle.y));
    const std::int32_t distance = math::normalize(dx, dy, match.settings.logic_version).whole();
    if (distance > SENTRY_RANGE) {
        return std::nullopt;
    }

    const std::int32_t ground =
        cast_ray(match, Fixed::from_int(muzzle.x).raw(), Fixed::from_int(muzzle.y).raw(), dx.raw(), dy.raw(), distance);
    if (ground >= 0) {
        return std::nullopt;
    }

    return distance;
}

// The nearest enemy worm it sees move, or no_object.
ObjectId find_target(const MatchState& match, const Projectile& projectile) {
    ObjectId nearest = NO_OBJECT;
    std::int32_t nearest_distance = SENTRY_RANGE + 1;
    const SlotList& entities = match.world.entities;
    for (std::size_t index = 0; index < entities.size(); ++index) {
        const ObjectId id = entities[index];
        if (!enemy(match, projectile, id) || !moving(match, id)) {
            continue;
        }

        const std::optional<std::int32_t> distance = in_sight(match, projectile, id);
        if (distance && *distance < nearest_distance) {
            nearest = id;
            nearest_distance = *distance;
        }
    }

    return nearest;
}

// The first worm a bullet from the gun along the unit (dx, dy) passes close
// to, short of the landscape and of its range, or no_object.
ObjectId bullet_hits(const MatchState& match, Muzzle muzzle, Fixed dx, Fixed dy) {
    std::int32_t reach = SENTRY_RANGE;
    const std::int32_t ground =
        cast_ray(match, Fixed::from_int(muzzle.x).raw(), Fixed::from_int(muzzle.y).raw(), dx.raw(), dy.raw(), reach);
    if (ground >= 0) {
        reach = ground;
    }

    ObjectId hit = NO_OBJECT;
    const SlotList& entities = match.world.entities;
    for (std::size_t index = 0; index < entities.size(); ++index) {
        const ObjectId id = entities[index];
        if (kind_tag_of(match, id) != KindTag::WORM) {
            continue;
        }

        const EntityBlock& entity = entity_of(match, id)->block;
        const std::int64_t off_x = std::int64_t{entity.x.whole()} - muzzle.x;
        const std::int64_t off_y = std::int64_t{entity.y.whole()} - muzzle.y;
        const std::int64_t along = ((off_x * dx.raw()) + (off_y * dy.raw())) >> 16;
        const std::int64_t aside = ((off_x * dy.raw()) - (off_y * dx.raw())) >> 16;
        if (along > 0 && along <= reach && (aside < 0 ? -aside : aside) <= SENTRY_BULLET_REACH) {
            reach = static_cast<std::int32_t>(along);
            hit = id;
        }
    }

    return hit;
}

// Its gun turns toward its target by up to its turn a frame. What is left of
// the turn after it, in sine-table units either way.
std::int32_t turn_gun(Projectile& projectile, ObjectId target, const MatchState& match) {
    const Muzzle muzzle = muzzle_of(projectile);
    const EntityBlock& aim = entity_of(match, target)->block;
    const math::Angle wanted = math::atan2(Fixed::from_int(math::wrapping_sub(aim.y.whole(), muzzle.y)),
                                           Fixed::from_int(math::wrapping_sub(aim.x.whole(), muzzle.x)));
    ProjectileBlock& block = projectile.block;
    std::int32_t off = (std::int32_t{wanted.units} - block.heading) & 0xFFFF;
    if (off >= 0x8000) {
        off -= 0x10000;
    }

    const std::int32_t step = std::clamp(off, -SENTRY_TURN, SENTRY_TURN);
    block.heading = (block.heading + step) & 0xFFFF;
    return off - step;
}

// One bullet along its gun, strayed by up to its error either way.
void fire_bullet(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const Muzzle muzzle = muzzle_of(projectile);
    const auto roll = static_cast<std::int32_t>(draw_match_random(match) & 0xFFFFU);
    const std::int32_t stray = (2 * SENTRY_ERROR * (roll - 0x8000)) / 0x10000;
    const math::Angle path{static_cast<std::uint16_t>((projectile.block.heading + stray) & 0xFFFF)};
    const Fixed path_x = math::cosine(path);
    const Fixed path_y = math::sine(path);

    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::SENTRY_SHOT);
    const ObjectId hit = bullet_hits(match, muzzle, path_x, path_y);
    if (hit == NO_OBJECT) {
        return;
    }

    const auto push = [](Fixed along) {
        return static_cast<std::int32_t>((std::int64_t{along.raw()} * SENTRY_PUSH) >> 16);
    };
    send_to(delivery, hit,
            Push{.kind = PushKind::GUNFIRE,
                 .x = Fixed::from_int(muzzle.x),
                 .y = Fixed::from_int(muzzle.y),
                 .dx = push(path_x),
                 .dy = push(path_y),
                 .damage = SENTRY_BULLET_DAMAGE,
                 .team = projectile.block.dig_time});
}

// A team has one gun at a time: setting down another takes down the rest.
void take_down_others(const Projectile& projectile, std::int32_t team, MatchState& match) {
    const SlotList& entities = match.world.entities;
    for (std::size_t index = 0; index < entities.size(); ++index) {
        auto* const node = match.objects.find(entities[index]);
        auto* const other = node == nullptr ? nullptr : std::get_if<Projectile>(&node->kind);
        if (other == nullptr || other == &projectile || other->block.shot.flight != Flight::SENTRY_ARMED ||
            other->block.dig_time != team) {
            continue;
        }

        set_mode(other->block, SentryMode::TAKEN_DOWN);
    }
}

// It stands on the land below it; with none there it falls.
bool standing(const MatchState& match, const EntityBlock& entity) {
    for (std::int32_t below = 1; below <= SENTRY_FOOT; ++below) {
        if (landscape_solid(match, entity.x.whole(), entity.y.whole() + below)) {
            return true;
        }
    }

    return false;
}

// With its health gone it blows up at its next frame, as a shot whose fuse
// has run out does.
void break_down(Projectile& projectile) {
    ProjectileBlock& block = projectile.block;
    if (block.fuse_left_ms > 0) {
        return;
    }

    block.shot.flight = Flight::BALLISTIC;
    block.fuse_left_ms = 0;
    projectile.entity.block.settle_hold = 0;
    set_shot_state(projectile.entity.block, ProjectileState::EXPLODING);
}

}  // namespace

void arm_sentry_gun(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    block.shot.flight = Flight::SENTRY_ARMED;
    block.dig_time = block.launch.team;
    block.heading = block.launch.speed_x.raw() < 0 ? std::int32_t{math::HALF_TURN.units} : 0;
    block.jump_sound_frame = math::wrapping_sub(turn_number(delivery.context()), 1);
    set_mode(block, SentryMode::GUARDING);
    block.fuse_left_ms = SENTRY_HEALTH;
    block.dig_frames = 0;
    block.surfaced = 0;
    set_target(block, NO_OBJECT);
    stop_flight_sound(delivery);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::SENTRY_DEPLOY);

    if (block.launch.team != 0) {
        take_down_others(projectile, block.launch.team, delivery.context());
        send_manager(delivery, ProjectileGone{.team = block.launch.team});
        // Its team heard it was gone; its blast is its own.
        block.launch.team = 0;
    }
}

void sentry_gun_blasted(Projectile& projectile, const Message& message, MatchDelivery& delivery) {
    const auto blast = decode<Explosion>(message);
    // The blast's push is undone at its next frame while it stands.
    const std::int32_t hit =
        blast_push(delivery, projectile.entity, blast.push_percent, blast.strength, blast.x, blast.y);
    projectile.block.fuse_left_ms = math::wrapping_sub(projectile.block.fuse_left_ms, hit);
    break_down(projectile);
}

void sentry_gun_struck(Projectile& projectile, const Message& message) {
    projectile.block.fuse_left_ms = math::wrapping_sub(projectile.block.fuse_left_ms, decode<Push>(message).damage);
    break_down(projectile);
}

void switch_off_sentry_gun(Projectile& projectile, MatchDelivery& delivery) {
    if (sentry_mode(projectile.block) == SentryMode::GUARDING) {
        set_mode(projectile.block, SentryMode::SWITCHED_OFF);
        projectile.entity.block.settle_hold = 0;
        stop_flight_sound(delivery);
        queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::SENTRY_OFF);
    }
}

void swallow_sentry_gun(Projectile& projectile) { set_mode(projectile.block, SentryMode::TAKEN_DOWN); }

void set_down_sentry_gun(MatchDelivery& delivery, ObjectId launcher, Fixed x, Fixed y) {
    const WeaponDef& gun = delivery.context().setup.bt.weapons[ids::bt_weapon_index(Weapon::SENTRY_GUN)];
    LaunchParams launch{};
    launch.x = x;
    launch.y = y;
    drop_projectile(delivery, launcher, weapon_settings<LaunchSettings>(gun).shots, launch);
}

bool sentry_gun_frame(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (entity.drowned != 0 || sentry_mode(block) == SentryMode::TAKEN_DOWN) {
        return false;
    }

    // Switched off, it lies where the pull or its fall leaves it.
    if (sentry_mode(block) == SentryMode::SWITCHED_OFF) {
        return true;
    }

    if (standing(match, entity)) {
        entity.speed_x = {};
        entity.speed_y = {};
        entity.spin = 0;
        entity.settle_hold = 1;
    } else {
        entity.settle_hold = 0;
    }

    // One burst a turn.
    const std::int32_t turn = turn_number(match);
    if (block.jump_sound_frame == turn) {
        return true;
    }

    ObjectId target = target_of(block);
    if (target != NO_OBJECT && (!enemy(match, projectile, target) || !in_sight(match, projectile, target))) {
        target = NO_OBJECT;
        set_target(block, target);
        block.surfaced = 0;
        stop_flight_sound(delivery);
    }

    if (target == NO_OBJECT) {
        target = find_target(match, projectile);
        if (target == NO_OBJECT) {
            return true;
        }

        // It beeps as it locks on, and its gun whines as it turns until the
        // burst is over.
        set_target(block, target);
        block.dig_frames = SENTRY_LOCK_FRAMES;
        block.surfaced = SENTRY_BURST;
        queue_bt_sound(delivery, entity, ids::BtSound::SENTRY_LOCK);
        start_flight_sound(delivery, entity, bt_looping_sound_id(ids::BtSound::SENTRY_TURN));
        return true;
    }

    const std::int32_t off = turn_gun(projectile, target, match);
    if (block.dig_frames > 0) {
        --block.dig_frames;
        return true;
    }

    if (off < -SENTRY_AIMED || off > SENTRY_AIMED) {
        return true;
    }

    fire_bullet(projectile, delivery);
    block.dig_frames = 1;
    if (--block.surfaced == 0) {
        block.jump_sound_frame = turn;
        set_target(block, NO_OBJECT);
        stop_flight_sound(delivery);
    }

    return true;
}

}  // namespace wh::sim
