// SPDX-License-Identifier: GPL-3.0-or-later
// A gas cloud: it drifts with the wind and at random, rises, fades, and
// poisons the worms near it.
#include <objects/gas_cloud.hh>

#include <manager/turn.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <world/entities.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/poisoned.hh>

#include <cstdint>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_add;

// Its start.
constexpr std::int32_t CLOUD_SPRITE = 0x200260;
constexpr std::int32_t SMALLEST_REACH = 1;
constexpr std::int32_t LARGEST_REACH = 23;
constexpr std::int32_t FIRST_SPRITE_FRAME = 0x70000;
constexpr std::int32_t SPRITE_FRAMES = 0x3FF;
constexpr Fixed CLOUD_DRAG = Fixed::from_raw(0xF333);
constexpr Fixed CLOUD_RISE = Fixed::from_raw(-9830);
constexpr std::int32_t AGEING_BASE = 983;
constexpr std::int32_t AGEING_DIVISOR = 200;
// One of Bait & Tackle's lasts from 120 to 160 frames where WA's last from 50
// to 67, spreads wider, and hangs in the air: it hardly rises.
constexpr std::int32_t SLOW_AGEING_BASE = 410;
constexpr std::int32_t SLOW_AGEING_MULTIPLIER = 136;
constexpr std::int32_t SLOW_AGEING_DIVISOR = 327;
constexpr std::int32_t WIDE_REACH = 34;
// Its picture's flag that has it drawn half seen through.
constexpr std::int32_t SEEN_THROUGH = 0x4000000;
constexpr Fixed HANGING_RISE = Fixed::from_raw(-1000);
// Its frame: by the rules it rises before it falls.
constexpr std::int32_t POISON_PERIOD = 11;
constexpr std::int32_t REACH_BORDER = 12;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 50;
// The worms it poisons: the standing, moving, jumping and swinging ones.
constexpr std::uint32_t POISONED_LAYERS = 0x3C;
// Message POISONED's poison bit for gas.
constexpr std::int32_t GAS_POISON = 1;

// A random push of up to half a pixel either way, from a draw's low word.
std::int32_t jitter(std::uint32_t draw) { return static_cast<std::int32_t>(static_cast<std::uint16_t>(draw)) - 0x8000; }

// Message FRAME.
void frame(GasCloud& cloud, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    GasCloudBlock& block = cloud.block;
    block.x += block.speed_x;

    if (match.settings.rules().gas_rises_first()) {
        block.speed_y += block.rise;
        block.y += block.speed_y;
    } else {
        block.y += block.speed_y;
        block.speed_y += block.rise;
    }

    const std::int32_t drift_x = wrapping_add(jitter(draw_match_random(match)), match.world.water.wind);
    block.speed_x += Fixed::from_raw(drift_x / 2);
    block.speed_y += Fixed::from_raw(jitter(draw_match_random(match)) / 2);
    const Fixed drag = match.setup.mirrored_scatter != 0 ? Fixed::from_raw(Fixed::ONE_RAW) - block.drag : block.drag;
    block.speed_x = drag * block.speed_x;
    block.speed_y = drag * block.speed_y;
    block.age = wrapping_add(block.age, block.ageing);

    if (static_cast<std::int32_t>(static_cast<std::uint32_t>(block.age) & 0xFFFF0000U) >= Fixed::ONE_RAW) {
        // When it goes: it fades out of the match.
        match.objects.remove(delivery.self());
        return;
    }

    if (match.data.frame.frame % POISON_PERIOD == 0) {
        const std::int32_t swell =
            math::wrapping_mul(block.age, math::wrapping_sub(block.largest, block.smallest)) >> 16;
        poison_near(delivery, block.x, block.y, wrapping_add(wrapping_add(swell, block.smallest), REACH_BORDER),
                    block.strength, block.team);
    }

    hold_physics(match, HELD_PHYSICS_FRAMES);
}

}  // namespace

void poison_near(MatchDelivery& delivery, Fixed x, Fixed y, std::int32_t reach, std::int32_t amount,
                 std::int32_t team) {
    MatchState& match = delivery.context();
    const Poisoned poison{.amount = amount, .bit = GAS_POISON, .source_team = team};

    // The list is read again after each worm, as a worm poisoned may leave
    // it.
    for (std::size_t index = 0; index < match.world.entities.size(); ++index) {
        const ObjectId target = match.world.entities[index];
        const EntityBase* const entity = entity_of(match, target);
        if (entity == nullptr || ((1U << (std::to_underlying(entity->block.layer) & 31U)) & POISONED_LAYERS) == 0) {
            continue;
        }

        const std::int32_t across = (x - entity->block.x).whole();
        const std::int32_t down = (y - entity->block.y).whole();
        if (wrapping_add(math::wrapping_abs(across), math::wrapping_abs(down)) <= reach) {
            send_to(delivery, target, poison);
        }
    }
}

ObjectId construct_gas_cloud(MatchState& match, ObjectId owner, Fixed x, Fixed y, std::int32_t strength,
                             std::int32_t team) {
    GasCloudBlock block{};
    block.strength = strength;
    block.x = x;
    block.y = y;
    block.sprite = CLOUD_SPRITE;
    block.ageing =
        static_cast<std::int32_t>(static_cast<std::uint16_t>(draw_match_random(match))) / AGEING_DIVISOR + AGEING_BASE;
    block.smallest = SMALLEST_REACH;
    block.largest = LARGEST_REACH;
    block.sprite_frame = static_cast<std::int32_t>(match.data.frame.frame & SPRITE_FRAMES) + FIRST_SPRITE_FRAME;
    block.drag = CLOUD_DRAG;
    block.rise = CLOUD_RISE;
    block.team = team;
    return match.objects.add(owner, GasCloud{.keys = {}, .block = block});
}

void release_gas_cloud(MatchDelivery& delivery, Fixed x, Fixed y, Fixed speed_x, Fixed speed_y, std::int32_t strength,
                       std::int32_t team) {
    MatchState& match = delivery.context();
    const ObjectId owner = find_registered(match.objects, 0, RegistryKind::LAUNCHER);
    if (owner == NO_OBJECT) {
        match.unported.note("a cloud of gas without its launcher");
        return;
    }

    GasCloudBlock& cloud = match.objects.get<GasCloud>(construct_gas_cloud(match, owner, x, y, strength, team)).block;
    cloud.sprite = SEEN_THROUGH | std::to_underlying(ids::BtSprite::GAS_PUFF);
    cloud.ageing = SLOW_AGEING_BASE + ((cloud.ageing - AGEING_BASE) * SLOW_AGEING_MULTIPLIER / SLOW_AGEING_DIVISOR);
    cloud.largest = WIDE_REACH;
    cloud.rise = HANGING_RISE;
    cloud.speed_x = speed_x;
    cloud.speed_y = speed_y;
}

void receive(GasCloud& cloud, const Message& message, MatchDelivery& delivery) {
    if (message.id == MessageId::FRAME) {
        frame(cloud, delivery);
    }

    // Its sprite (message RENDER) is drawing; it owns nothing to pass the rest on
    // to.
}

}  // namespace wh::sim
