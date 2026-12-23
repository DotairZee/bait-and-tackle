// SPDX-License-Identifier: GPL-3.0-or-later
#include <objects/vehicle_effects.hh>

#include <match/draws.hh>

#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/events/effects_thrown.hh>
#include <wh/sim/vehicles.hh>

#include <cstdint>
#include <optional>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t PIXEL = Fixed::ONE_RAW;
// A running worm's puff is drawn so far below it.
constexpr std::int32_t PUFF_DROP = 8;

void draw_secondary(MatchState& match, std::int32_t times) {
    for (std::int32_t draw = 0; draw < times; ++draw) {
        static_cast<void>(draw_secondary_random(match));
    }
}

VehiclePoint point_of(const Vehicle& vehicle, std::int32_t across, std::int32_t down) {
    return vehicle_point(vehicle.block, {.x = vehicle.entity.block.x, .y = vehicle.entity.block.y}, across, down);
}

void one_puff(const VehiclePoint& at, MatchDelivery& delivery) {
    delivery.emit(DustPuffed{.running = true, .x = at.x, .y = at.y - Fixed::from_int(PUFF_DROP), .rate = PIXEL});
}

// Where its exhaust comes out, from its middle, facing right.
struct Pipe {
    std::int32_t across = 0;
    std::int32_t down = 0;
};

std::optional<Pipe> pipe_of(VehicleKind kind) {
    switch (kind) {
    case VehicleKind::TANK:
        return Pipe{.across = -48, .down = -6};
    case VehicleKind::HELICOPTER:
        return Pipe{.across = -20, .down = -16};
    case VehicleKind::MECH:
        return Pipe{.across = -24, .down = -34};
    case VehicleKind::DRILL_BOAT:
        return Pipe{.across = -46, .down = -12};
    case VehicleKind::ROCKET_CAR:
        return Pipe{.across = -46, .down = 4};
    default:
        return std::nullopt;
    }
}

}  // namespace

void puff(Vehicle& vehicle, bool engine_runs, bool grounded, MatchDelivery& delivery) {
    // The frames between two puffs of each.
    constexpr std::int32_t IDLING = 24;
    constexpr std::int32_t DRIVING = 9;
    constexpr std::int32_t DUST = 7;
    constexpr std::int32_t SMOKE = 14;
    constexpr std::int32_t HEAVY_SMOKE = 6;
    constexpr std::int32_t LARGE_CYCLE = IDLING * DRIVING * DUST * SMOKE;
    constexpr std::int32_t DUST_SPEED = PIXEL * 8 / 10;
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    block.puff_phase = (block.puff_phase + 1) % LARGE_CYCLE;
    const auto every = [&block](std::int32_t frames) { return block.puff_phase % frames == 0; };
    const std::int32_t fast = math::wrapping_abs(block.drive);
    const bool works = fast != 0 || block.lifting != 0;
    if (const auto pipe = pipe_of(block.kind); pipe && engine_runs && every(works ? DRIVING : IDLING)) {
        one_puff(point_of(vehicle, pipe->across, pipe->down), delivery);
    }

    if (grounded && fast >= DUST_SPEED && every(DUST)) {
        const std::int32_t behind = block.drive * block.facing > 0 ? -1 : 1;
        one_puff(point_of(vehicle, behind * traits.width / 3, traits.height / 2 - 2), delivery);
    }

    if (block.health * 2 <= traits.health && every(block.health * 4 <= traits.health ? HEAVY_SMOKE : SMOKE)) {
        MatchState& match = delivery.context();
        const VehiclePoint at = point_of(vehicle, -traits.width / 5, -traits.height / 3);
        delivery.emit(FireSmoked{.x = at.x,
                                 .y = at.y,
                                 .kind = FireSmoke::BURNING,
                                 .count = 1,
                                 .secondary_random = match.data.random.secondary_random});
        draw_secondary(match, 3);
    }
}

void kick_up_dust(const Vehicle& vehicle, MatchDelivery& delivery) {
    constexpr std::int32_t PUFFS = 6;
    const VehicleTraits& traits = traits_of(vehicle.block.kind);
    for (std::int32_t index = 0; index < PUFFS; ++index) {
        const std::int32_t across = (2 * index + 1 - PUFFS) * traits.width / (2 * PUFFS);
        one_puff(point_of(vehicle, across, traits.height / 2 - 2), delivery);
    }
}

void throw_sparks(const Vehicle& vehicle, std::int32_t way, MatchDelivery& delivery) {
    constexpr std::int32_t SPARKS = 5;
    constexpr std::int32_t DRAWS = 4;
    MatchState& match = delivery.context();
    const EntityBlock& entity = vehicle.entity.block;
    const std::int32_t edge = traits_of(vehicle.block.kind).width / 2;
    for (std::int32_t spark = 0; spark < SPARKS; ++spark) {
        delivery.emit(SparkThrown{.x = entity.x + Fixed::from_int(way * edge),
                                  .y = entity.y,
                                  .secondary_random = match.data.random.secondary_random});
        draw_secondary(match, DRAWS);
    }
}

void eject_case(const Vehicle& vehicle, MatchDelivery& delivery) {
    constexpr std::int32_t DRAWS = 2;
    MatchState& match = delivery.context();
    const VehiclePoint at = vehicle_gun(vehicle);
    delivery.emit(CaseEjected{.x = at.x,
                              .y = at.y,
                              .facing = vehicle.block.facing,
                              .shotgun = false,
                              .gravity = match.world.water.gravity,
                              .secondary_random = match.data.random.secondary_random});
    draw_secondary(match, DRAWS);
}

}  // namespace wh::sim
