// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/orbital_laser.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <match/send.hh>
#include <weapons/projectile_sound.hh>
#include <world/crater.hh>
#include <world/entities.hh>
#include <world/physics.hh>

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
    layer_bit(Layer::MINES) | layer_bit(Layer::CRATES) | layer_bit(Layer::OIL_DRUMS) | layer_bit(Layer::PROJECTILES);
// It throws them away from its middle and up, in 16.16 pixels a frame.
constexpr std::int32_t THROW_ACROSS = 0x20000;
constexpr std::int32_t THROW_UP = -0x30000;
// It burns the land in overlapping cuts of the Mole Bomb's tunnel's size, 19
// by 18 pixels, 8 apart.
constexpr std::size_t BURN_CUT = 1;
constexpr std::int32_t BURN_STEP = 8;
constexpr std::int32_t BURN_HALF_CUT = 9;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 50;

struct Beam {
    std::int32_t x = 0;     // its middle
    std::int32_t from = 0;  // the rows it reaches this frame, `from` left out
    std::int32_t to = 0;
};

// Everything whose middle the beam's end passes this frame, found first, as
// a strike changes the lists.
void strike(const Projectile& projectile, const Beam& beam, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    std::vector<ObjectId> struck;
    for (std::size_t index = 0; index < match.world.entities.size(); ++index) {
        const ObjectId id = match.world.entities[index];
        const EntityBase* const entity = entity_of(match, id);
        if (entity == nullptr) {
            continue;
        }

        const EntityBlock& at = entity->block;
        const std::int32_t across = math::wrapping_abs(math::wrapping_sub(at.x.whole(), beam.x));
        if (id != delivery.self() && (layer_bit(at.layer) & STRUCK_LAYERS) != 0 && across <= LASER_HALF_WIDTH &&
            at.y.whole() > beam.from && at.y.whole() <= beam.to) {
            struck.push_back(id);
        }
    }

    for (const ObjectId id : struck) {
        const EntityBase* const entity = entity_of(match, id);
        if (entity == nullptr) {
            continue;
        }

        const Fixed x = entity->block.x;
        send_to(delivery, id,
                Push{.kind = PushKind::DRAGON_BALL,
                     .x = x,
                     .y = Fixed::from_int(beam.from),
                     .dx = x.whole() < beam.x ? -THROW_ACROSS : THROW_ACROSS,
                     .dy = THROW_UP,
                     .damage = LASER_DAMAGE,
                     .team = projectile.block.launch.team});
    }
}

void burn(const Beam& beam, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    constexpr std::int32_t FARTHEST = LASER_HALF_WIDTH - BURN_HALF_CUT;
    for (std::int32_t y = beam.from + BURN_STEP; y <= beam.to; y += BURN_STEP) {
        for (std::int32_t across = -FARTHEST; across <= FARTHEST; across += BURN_STEP) {
            if (cut_meets_landscape(match, BURN_CUT, beam.x + across, y)) {
                cut_landscape(delivery, BURN_CUT, beam.x + across, y);
            }
        }
    }
}

}  // namespace

bool laser_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(match, HELD_PHYSICS_FRAMES);
    set_focus(match, block.launch.target_x, block.launch.target_y);
    if (block.dig_time == 0) {
        block.heading = entity.y.whole();
        queue_bt_sound(delivery, entity, ids::BtSound::LASER_CHARGE);
    }

    if (++block.dig_time <= LASER_CHARGE_FRAMES) {
        return true;
    }

    if (block.dig_time == LASER_CHARGE_FRAMES + 1) {
        start_flight_sound(delivery, entity, bt_looping_sound_id(ids::BtSound::LASER_BEAM));
    }

    const std::int32_t bottom =
        std::min(math::wrapping_add(block.launch.target_y.whole(), LASER_PAST_TARGET), match.data.frame.water_level);
    if (block.heading >= bottom) {
        // The rest of its time it burns where it is.
        return ++block.dig_frames < LASER_LINGER_FRAMES;
    }

    const Beam beam{
        .x = entity.x.whole(), .from = block.heading, .to = std::min(block.heading + LASER_PIXELS_A_FRAME, bottom)};
    block.heading = beam.to;
    burn(beam, delivery);
    strike(projectile, beam, delivery);
    return true;
}

}  // namespace wh::sim
