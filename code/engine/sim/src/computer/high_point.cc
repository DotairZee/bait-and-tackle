// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for a high place to teleport its worm to, when the
// water rises in sudden death or its plan finds nothing to do. It tries 50
// random places, pausing before each: each is dropped to the ground, and
// kept when the water is not near on both sides, nothing is within 64
// pixels, it is at least 256 pixels from the worm, and it scores best, the
// higher and the farther the better.
#include <computer/computer.hh>
#include <computer/places.hh>
#include <computer/thinking.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>
#include <world/collision.hh>

#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_sub;

constexpr std::int32_t PIXEL = 0x10000;

// A worm's shape, which the ground is found for.
constexpr std::uint32_t WORM_SHAPE = 3;

// The ground is looked for 8 pixels at a time, then a pixel at a time, no
// lower than 64 pixels above the water.
constexpr std::int32_t COARSE_STEP = 8 * PIXEL;
constexpr std::int32_t ABOVE_WATER = 64;

constexpr std::int32_t TRIES = 50;

// A place is passed over with the water near on both sides (both risks
// added), with a worm, a mine, a crate or a drowned barrel within 64
// pixels, or within 256 of the worm, across and up added.
constexpr std::int32_t MOST_WATER_RISK = 0x9999;
constexpr std::uint32_t CROWDING_LAYERS = layer_bit(Layer::STANDING_WORMS) | layer_bit(Layer::MINES) |
                                          layer_bit(Layer::CRATES) | layer_bit(Layer::UNKNOWN_12);
constexpr std::int32_t LEAST_ROOM = 64 * PIXEL;
constexpr std::int32_t LEAST_DISTANCE = 256 * PIXEL;
// Each pixel up counts as much as 40 pixels across or up.
constexpr std::int32_t HEIGHT_WEIGHT = 40;

// The worm's own weapon: none, or the Teleport, lets it look.
constexpr std::size_t WORM_FIXED_WEAPON_WORD = 15;

constexpr std::uint32_t LOW_BITS = 0xFFFFU;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16U);
}

[[nodiscard]] bool fits(const MatchState& match, std::uint32_t layers, std::int32_t x, std::int32_t y) {
    return probe_shape(match, WORM_SHAPE, Fixed::from_raw(x), Fixed::from_raw(y), layers) == NO_OBJECT;
}

// A random place across the map, from a draw's low 16 bits. WA.exe draws
// the height across the map's width too.
[[nodiscard]] std::int32_t random_place(ComputerBlock& block, std::int32_t width) {
    return to_fixed(
        static_cast<std::int32_t>((step_computer_random(block) & LOW_BITS) % static_cast<std::uint32_t>(width)));
}

// One try: a random place, kept when it is better than the best.
void try_place(HighPointFrame& frame, Computer& computer, MatchState& match) {
    ComputerBlock& block = computer.block;
    const std::int32_t width = match.setup.map_width;
    const std::int32_t x = random_place(block, width);
    std::int32_t y = random_place(block, width);
    const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
    const std::uint32_t layers = match.objects.get<Worm>(worm).entity.block.collides_with;
    const std::optional<std::int32_t> score = high_place_score(match, layers, frame.worm_x, frame.worm_y, x, y);
    if (!score.has_value() || (frame.found != 0 && score.value() <= frame.best)) {
        return;
    }

    computer.run.high_x = x;
    computer.run.high_y = y;
    frame.best = score.value();
    frame.found = 1;
}

}  // namespace

bool drop_to_ground(const MatchState& match, std::uint32_t layers, std::int32_t x, std::int32_t& y) {
    if (!fits(match, layers, x, y)) {
        return false;
    }

    const std::int32_t lowest = to_fixed(match.data.frame.water_level - ABOVE_WATER);
    while (fits(match, layers, x, wrapping_add(y, COARSE_STEP))) {
        if (y >= lowest) {
            return false;
        }

        y = wrapping_add(y, COARSE_STEP);
    }

    while (fits(match, layers, x, wrapping_add(y, PIXEL))) {
        if (y >= lowest) {
            break;
        }

        y = wrapping_add(y, PIXEL);
    }

    return true;
}

std::optional<std::int32_t> high_place_score(const MatchState& match, std::uint32_t layers, std::int32_t from_x,
                                             std::int32_t from_y, std::int32_t x, std::int32_t& y) {
    if (!drop_to_ground(match, layers, x, y)) {
        return std::nullopt;
    }

    if (wrapping_add(water_risk(match, x >> 16, y >> 16, -1), water_risk(match, x >> 16, y >> 16, 1)) >
        MOST_WATER_RISK) {
        return std::nullopt;
    }

    if (const std::optional<std::int32_t> nearest = nearest_in_layers(match, x, y, CROWDING_LAYERS);
        nearest.has_value() && nearest.value() < LEAST_ROOM) {
        return std::nullopt;
    }

    const std::int32_t across = wrapping_abs(wrapping_sub(from_x, x));
    const std::int32_t up = wrapping_abs(wrapping_sub(from_y, y));
    if (wrapping_add(across, up) < LEAST_DISTANCE) {
        return std::nullopt;
    }

    return wrapping_add(wrapping_sub(across, wrapping_mul(y, HEIGHT_WEIGHT)), up);
}

// The search: nothing while the worm holds another weapon of its own or
// the team cannot use the Teleport. It gives whether it found a place.
Flowed step(HighPointFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const ComputerBlock& block = computer.block;

    if (frame.at == 0) {
        const std::int32_t own = block.worm_answer[WORM_FIXED_WEAPON_WORD];
        if ((own != 0 && own != static_cast<std::int32_t>(Weapon::TELEPORT)) ||
            available_ammo(match, static_cast<std::uint32_t>(block.team), Weapon::TELEPORT) == 0) {
            return give(0);
        }

        const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
        const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
        frame.worm_x = at.x.raw();
        frame.worm_y = at.y.raw();
        frame.at = 1;
        return pause();
    }

    try_place(frame, computer, match);
    ++frame.tries;
    if (frame.tries < TRIES) {
        return pause();
    }

    return give(frame.found);
}

}  // namespace wh::sim
