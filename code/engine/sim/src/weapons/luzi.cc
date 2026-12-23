// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/luzi.hh>

#include <manager/turn.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <objects/vehicle.hh>
#include <weapons/projectile.hh>
#include <weapons/shown.hh>
#include <weapons/struck_worms.hh>
#include <weapons/worms_at_hand.hh>
#include <world/entities.hh>
#include <world/line.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;
// The things other than worms it hits: mines, crates and drums.
constexpr std::uint32_t THING_LAYERS = 0x21C00U;
// How near its way they are hit, in pixels.
constexpr std::int32_t WORM_HALF = 12;
constexpr std::int32_t THING_HALF = 9;
// It is gone this far past the map's sides and top.
constexpr std::int32_t OFF_MAP = 300;
// How far round where it met the land the slope there is felt for.
constexpr std::int32_t SLOPE_REACH = 4;

struct Way {
    std::int32_t dx = 0;
    std::int32_t dy = 0;
};

// The way out of the land at a pixel, by what is free round it: longer the
// more of it lies to one side.
Way out_of_land(const MatchState& match, std::int32_t x, std::int32_t y) {
    Way out{};
    for (std::int32_t across = -SLOPE_REACH; across <= SLOPE_REACH; ++across) {
        for (std::int32_t down = -SLOPE_REACH; down <= SLOPE_REACH; ++down) {
            if (!landscape_solid(match, x + across, y + down)) {
                out.dx += across;
                out.dy += down;
            }
        }
    }

    return out;
}

// A bolt's way mirrored where it met the land; straight back where the land
// has no side to it, or the way already leads out of it.
Way mirrored(const Way& way, const Way& out) {
    const std::int64_t into = (std::int64_t{way.dx} * out.dx) + (std::int64_t{way.dy} * out.dy);
    if (into >= 0) {
        return {.dx = math::wrapping_neg(way.dx), .dy = math::wrapping_neg(way.dy)};
    }

    const std::int64_t square = (std::int64_t{out.dx} * out.dx) + (std::int64_t{out.dy} * out.dy);
    return {.dx = static_cast<std::int32_t>(way.dx - (2 * into * out.dx / square)),
            .dy = static_cast<std::int32_t>(way.dy - (2 * into * out.dy / square))};
}

Fixed along(Fixed from, std::int32_t speed, std::int32_t steps) {
    return Fixed::from_raw(math::wrapping_add(from.raw(), math::wrapping_mul(speed, steps)));
}

// Whether something at (x, y) is less than `half` pixels from the bolt's way
// over its next `steps`, and nearest to it between its ends. Each part of a way
// starts where the last one ended, so it is met once.
bool on_way(const EntityBlock& bolt, const Way& way, std::int32_t steps, const EntityBlock& thing, std::int32_t half) {
    const std::int64_t dx = std::int64_t{thing.x.raw()} - bolt.x.raw();
    const std::int64_t dy = std::int64_t{thing.y.raw()} - bolt.y.raw();
    const std::int64_t on = ((dx * way.dx) + (dy * way.dy)) / Fixed::ONE_RAW;
    const std::int64_t off = ((dx * way.dy) - (dy * way.dx)) / Fixed::ONE_RAW;
    const std::int64_t reach = std::int64_t{half} * Fixed::ONE_RAW;
    return on > 0 && on <= std::int64_t{steps} * Fixed::ONE_RAW && off < reach && off > -reach;
}

// Whether the bolt leaves this worm alone: the one that let it go, until the
// bolt has bounced and the worm has fired its whole burst, which harm would
// break off.
bool spares(const ProjectileBlock& block, const WormBlock& worm) {
    const bool own = static_cast<std::int32_t>(worm.team) == block.launch.team &&
                     static_cast<std::int32_t>(worm.slot) == block.launch.worm;
    return own && (block.surfaced == 0 || worm.burst_shots < worm.burst_length);
}

// Hurts what is on its next steps: each worm once, and each mine, drum and
// crate.
void hurt_on_way(Projectile& projectile, const Way& way, std::int32_t steps, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    const EntityBlock bolt = projectile.entity.block;
    const Struck struck = struck_once(block);
    std::vector<ObjectId> met;
    for (const ObjectId id : worms_in_play(match)) {
        const Worm& worm = match.objects.get<Worm>(id);
        if (has_struck(struck, worm.block) || spares(block, worm.block) ||
            !on_way(bolt, way, steps, worm.entity.block, WORM_HALF)) {
            continue;
        }

        note_struck(struck, worm.block);
        met.push_back(id);
    }

    const std::uint32_t things = with_vehicles(match, THING_LAYERS);
    for (const ObjectId id : match.world.entities.slots()) {
        const EntityBase* const entity = id != NO_OBJECT ? entity_of(match, id) : nullptr;
        if (entity != nullptr && ((1U << (std::to_underlying(entity->block.layer) & 31U)) & things) != 0 &&
            on_way(bolt, way, steps, entity->block, THING_HALF)) {
            met.push_back(id);
        }
    }

    for (const ObjectId id : met) {
        send_to(delivery, id,
                Push{.kind = PushKind::GUNFIRE,
                     .x = bolt.x,
                     .y = bolt.y,
                     .dx = 0,
                     .dy = 0,
                     .damage = block.fragments[luzi_fragment::DAMAGE],
                     .team = block.launch.team});
    }
}

bool off_map(const MatchState& match, const EntityBlock& bolt) {
    return bolt.y.whole() >= match.data.frame.water_level || bolt.y.whole() < match.setup.map_top.whole() - OFF_MAP ||
           bolt.x.whole() < -OFF_MAP || bolt.x.whole() > match.setup.map_width + OFF_MAP;
}

// The next part of its way starts here.
void turn_here(ProjectileBlock& block, const EntityBlock& entity) {
    block.dig_speed_x = block.dig_x;
    block.dig_speed_y = block.dig_y;
    block.dig_x = entity.x;
    block.dig_y = entity.y;
}

}  // namespace

void fire_luzi(MatchDelivery& delivery, const GunSettings& gun, const LaunchParams& shot) {
    ShotSet shots{};
    shots.first_shot.flight = Flight::LUZI;
    shots.first_shot.sprite = std::to_underlying(ids::BtSprite::LUZI_BOLT);
    shots.first_shot.fuse_ms = 1;
    shots.fragments[luzi_fragment::DAMAGE] = gun.damage;
    drop_projectile(delivery, find_registered(delivery.context().objects, 0, RegistryKind::LAUNCHER), shots, shot);
}

bool luzi_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (block.dig_time == 0) {
        // From where it was let go, not from where its first step took it.
        entity.x = block.launch.x;
        entity.y = block.launch.y;
        turn_here(block, entity);
        turn_here(block, entity);
        forget_struck(struck_once(block));
    }

    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(match, HELD_PHYSICS_FRAMES);
    ++block.dig_time;
    for (std::int32_t left = LUZI_SPEED; left > 0;) {
        const Way way{.dx = block.launch.speed_x.raw(), .dy = block.launch.speed_y.raw()};
        const std::int32_t ground = cast_ray(match, entity.x.raw(), entity.y.raw(), way.dx, way.dy, left);
        // It stops a step short of the land, to bounce from there.
        const std::int32_t steps = ground < 0 ? left : std::max(ground - 1, 0);
        hurt_on_way(projectile, way, steps, delivery);
        const Fixed land_x = along(entity.x, way.dx, ground);
        const Fixed land_y = along(entity.y, way.dy, ground);
        entity.x = along(entity.x, way.dx, steps);
        entity.y = along(entity.y, way.dy, steps);
        if (ground < 0) {
            break;
        }

        show_for_a_moment(delivery, ids::BtSprite::LUZI_SPARK, {.x = entity.x, .y = entity.y},
                          {.x = entity.x, .y = entity.y}, {.frames = LUZI_SPARK_FRAMES});
        if (block.surfaced == LUZI_BOUNCES) {
            return false;
        }

        ++block.surfaced;
        const Way on = mirrored(way, out_of_land(match, land_x.whole(), land_y.whole()));
        block.launch.speed_x = Fixed::from_raw(on.dx);
        block.launch.speed_y = Fixed::from_raw(on.dy);
        turn_here(block, entity);
        left -= steps + 1;
    }

    return block.dig_time < LUZI_FRAMES && !off_map(match, entity);
}

}  // namespace wh::sim
