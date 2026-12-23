// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/orbital_laser.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/send.hh>
#include <weapons/projectile_sound.hh>
#include <world/collision.hh>
#include <world/crater.hh>
#include <world/entities.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/layer.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;

// What the beam strikes: worms, mines, crates, oil drums, and a Sentry Gun
// standing guard, which is a shot.
constexpr std::uint32_t STRUCK_LAYERS =
    layer_bit(Layer::STANDING_WORMS) | layer_bit(Layer::MOVING_WORMS) | layer_bit(Layer::JUMPING_WORMS) |
    layer_bit(Layer::SWINGING_WORMS) | layer_bit(Layer::FLOATING_WORMS) | layer_bit(Layer::SWIMMING_WORMS) |
    layer_bit(Layer::MINES) | layer_bit(Layer::CRATES) | layer_bit(Layer::OIL_DRUMS) | layer_bit(Layer::PROJECTILES) |
    layer_bit(Layer::VEHICLES);
constexpr std::uint32_t SMALL_LAYERS = layer_bit(Layer::MINES);
constexpr std::uint32_t WIDE_LAYERS =
    layer_bit(Layer::CRATES) | layer_bit(Layer::OIL_DRUMS) | layer_bit(Layer::VEHICLES);
// How far they reach to each side, in pixels.
constexpr std::int32_t SMALL_HALF = 4;
constexpr std::int32_t WORM_HALF = 8;
constexpr std::int32_t WIDE_HALF = 11;
// It burns the land in overlapping cuts of the Mole Bomb's tunnel's size, 19
// by 18 pixels, 8 apart.
constexpr std::size_t BURN_CUT = 1;
constexpr std::int32_t BURN_STEP = 8;
constexpr std::int32_t BURN_HALF_CUT = 9;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 50;

// Something in the beam: the slopes between which it stands, seen from the
// satellite, and how far below it.
struct InBeam {
    ObjectId id = NO_OBJECT;
    std::int32_t below = 0;
    std::int32_t from = 0;
    std::int32_t to = 0;
};

// How far across per pixel down, in 65536ths.
std::int32_t slope(std::int32_t across, std::int32_t below) {
    return static_cast<std::int32_t>(std::int64_t{across} * Fixed::ONE_RAW / below);
}

std::int32_t half_across(std::uint32_t layer) {
    if ((layer & SMALL_LAYERS) != 0) {
        return SMALL_HALF;
    }

    return (layer & WIDE_LAYERS) != 0 ? WIDE_HALF : WORM_HALF;
}

std::vector<InBeam> in_beam(const Projectile& projectile, ObjectId self, const MatchState& match) {
    const EntityBlock& satellite = projectile.entity.block;
    std::vector<InBeam> found;
    for (std::size_t index = 0; index < match.world.entities.size(); ++index) {
        const ObjectId id = match.world.entities[index];
        const EntityBase* const entity = entity_of(match, id);
        if (entity == nullptr || id == self || (layer_bit(entity->block.layer) & STRUCK_LAYERS) == 0) {
            continue;
        }

        const std::int32_t below = math::wrapping_sub(entity->block.y.whole(), satellite.y.whole());
        if (below <= 0) {
            continue;
        }

        const std::int32_t across = math::wrapping_mul(
            projectile.block.direction, math::wrapping_sub(entity->block.x.whole(), satellite.x.whole()));
        const std::int32_t middle = slope(across, below);
        if (middle < LASER_NEAR_SLOPE || middle > LASER_FAR_SLOPE) {
            continue;
        }

        const std::int32_t half = slope(half_across(layer_bit(entity->block.layer)), below);
        found.push_back({.id = id, .below = below, .from = middle - half, .to = middle + half});
    }

    return found;
}

bool in_shadow(const InBeam& thing, const std::vector<InBeam>& others) {
    return std::ranges::any_of(others, [&thing](const InBeam& other) {
        return other.below < thing.below && other.from <= thing.from && other.to >= thing.to;
    });
}

void burn(const Projectile& projectile, const std::vector<InBeam>& things, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const EntityBlock& satellite = projectile.entity.block;
    const std::int32_t direction = projectile.block.direction;
    for (std::int32_t y = std::max(satellite.y.whole() + BURN_STEP, 0); y < match.data.frame.water_level;
         y += BURN_STEP) {
        const std::int32_t below = y - satellite.y.whole();
        const std::int32_t near = laser_across(LASER_NEAR_SLOPE, below) + BURN_HALF_CUT;
        const std::int32_t far = laser_across(LASER_FAR_SLOPE, below) - BURN_HALF_CUT;
        for (std::int32_t across = near; across <= far; across += BURN_STEP) {
            // A cut that would reach into a shadow is not made.
            const std::int32_t from = slope(across - BURN_HALF_CUT, below);
            const std::int32_t to = slope(across + BURN_HALF_CUT, below);
            const bool shaded = std::ranges::any_of(things, [&](const InBeam& thing) {
                return thing.below < below + BURN_HALF_CUT && thing.from <= to && thing.to >= from;
            });
            const std::int32_t x = satellite.x.whole() + (direction * across);
            if (!shaded && cut_meets_landscape(match, BURN_CUT, x, y)) {
                cut_landscape(delivery, BURN_CUT, x, y);
            }
        }
    }
}

// All of it at once: what is in the beam is found first, as a strike changes
// the lists.
void strike(const Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    const std::vector<InBeam> things = in_beam(projectile, delivery.self(), match);
    burn(projectile, things, delivery);
    for (const InBeam& thing : things) {
        const EntityBase* const entity = entity_of(match, thing.id);
        if (entity == nullptr || in_shadow(thing, things)) {
            continue;
        }

        send_to(delivery, thing.id,
                Push{.kind = PushKind::DRAGON_BALL,
                     .x = entity->block.x,
                     .y = entity->block.y,
                     .dx = 0,
                     .dy = 0,
                     .damage = LASER_DAMAGE,
                     .team = projectile.block.launch.team});
    }
}

// The satellite takes its place, so far behind the target that the middle of
// its beam goes through it.
void take_place(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    block.direction = block.launch.speed_x.raw() < 0 ? -1 : 1;
    entity.collides_with = 0;
    entity.settle_hold = 1;
    const std::int32_t below = std::max(block.launch.target_y.whole(), 0) + LASER_ABOVE;
    const std::int32_t behind = laser_across(LASER_MIDDLE_SLOPE, below);
    static_cast<void>(move_to(delivery.context(), delivery.self(),
                              block.launch.target_x - Fixed::from_int(math::wrapping_mul(block.direction, behind)),
                              Fixed::from_int(-LASER_ABOVE)));
}

}  // namespace

std::int32_t laser_across(std::int32_t slope, std::int32_t below) {
    return static_cast<std::int32_t>(std::int64_t{slope} * below / Fixed::ONE_RAW);
}

bool laser_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (block.dig_time == 0) {
        take_place(projectile, delivery);
        queue_bt_sound(delivery, entity, ids::BtSound::LASER_CHARGE);
    }

    entity.speed_x = {};
    entity.speed_y = {};
    hold_physics(match, HELD_PHYSICS_FRAMES);
    ++block.dig_time;
    // The match looks at the satellite until it fires, then at its target.
    if (block.dig_time <= LASER_CHARGED) {
        set_focus(match, entity.x, entity.y);
    } else {
        set_focus(match, block.launch.target_x, block.launch.target_y);
    }

    if (block.dig_time == LASER_CHARGED + 1) {
        start_flight_sound(delivery, entity, bt_looping_sound_id(ids::BtSound::LASER_BEAM));
    }

    if (block.dig_time == LASER_FIRED) {
        strike(projectile, delivery);
        stop_flight_sound(delivery);
    }

    return block.dig_time < LASER_GONE;
}

}  // namespace wh::sim
