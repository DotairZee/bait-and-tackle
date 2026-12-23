// SPDX-License-Identifier: GPL-3.0-or-later
#include <objects/vehicle_places.hh>

#include <manager/turn.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <objects/drop_point.hh>
#include <objects/vehicle.hh>
#include <world/collision.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/spawn_keys.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::uint32_t HUNDRED = 100;
// Above the map's top, where a parachute opens.
constexpr std::int32_t DROP_HEIGHT = -40;
constexpr std::int32_t HELD_FRAMES = 12;
// More than so many in play, and none is dropped.
constexpr std::size_t FULL_MAP = 2 * static_cast<std::size_t>(MOST_VEHICLES);

// The kinds the match has, guns or vehicles.
std::vector<VehicleKind> kinds_of(const VehicleSetup& setup, bool guns) {
    std::vector<VehicleKind> kinds;
    for (std::size_t index = 0; index < VEHICLE_KINDS; ++index) {
        const auto kind = static_cast<VehicleKind>(index);
        if (mounted_gun(kind) == guns && setup.has(kind)) {
            kinds.push_back(kind);
        }
    }

    return kinds;
}

std::uint32_t draw_below(MatchState& match, std::size_t count) {
    return ((draw_match_random(match) >> 8) & 0xFFFFU) % static_cast<std::uint32_t>(count);
}

// The kinds are dealt round, so no kind comes twice before each has come.
VehicleKind deal(MatchState& match, std::vector<VehicleKind>& left, const std::vector<VehicleKind>& all) {
    if (left.empty()) {
        left = all;
    }

    const auto drawn = left.begin() + static_cast<std::ptrdiff_t>(draw_below(match, left.size()));
    const VehicleKind kind = *drawn;
    left.erase(drawn);
    return kind;
}

std::size_t vehicles_in_play(const MatchState& match) {
    const SlotList& list = match.world.layers[static_cast<std::size_t>(Layer::VEHICLES)];
    std::size_t count = 0;
    for (std::size_t index = 0; index < list.size(); ++index) {
        count += list[index] != NO_OBJECT ? 1U : 0U;
    }

    return count;
}

// Whether one of the worms still to come stands where it would.
bool over_a_worm(const MatchState& match, VehicleKind kind, std::int32_t x, std::int32_t y) {
    constexpr std::int32_t WORM = 14;
    const VehicleTraits& traits = traits_of(kind);
    return std::ranges::any_of(match.spawn_keys.entries, [&](const SpawnKey& spawn) {
        return std::abs((spawn.key >> 16) - x) < traits.width / 2 + WORM &&
               std::abs((spawn.key & 0xFFFF) - y) < traits.height / 2 + WORM;
    });
}

struct Spot {
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// The nearest place to (x, y), a worm's, where it has room above the ground:
// it is much bigger than a worm. (x, y) itself if there is none.
Spot roomy_spot(const MatchState& match, VehicleKind kind, std::int32_t x, std::int32_t y) {
    constexpr std::int32_t FARTHEST = 160;
    constexpr std::int32_t HIGHEST = 72;
    constexpr std::int32_t STEP = 8;
    constexpr std::uint32_t IN_THE_WAY = layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::VEHICLES) |
                                         layer_bit(Layer::OIL_DRUMS) | layer_bit(Layer::MINES);
    const auto shape = static_cast<std::uint32_t>(FIRST_VEHICLE_SHAPE) + static_cast<std::uint32_t>(kind);
    const std::int32_t foot = y - traits_of(kind).height / 2;
    const auto fits = [&](std::int32_t at_x, std::int32_t at_y) {
        return probe_shape(match, shape, Fixed::from_int(at_x), Fixed::from_int(at_y), IN_THE_WAY) == NO_OBJECT;
    };
    for (const bool spares_worms : {true, false}) {
        for (std::int32_t away = 0; away <= FARTHEST; away += STEP) {
            for (const std::int32_t at_x : {x + away, x - away}) {
                std::int32_t up = 0;
                while (up <= HIGHEST && !fits(at_x, foot - up)) {
                    up += STEP / 2;
                }

                if (up <= HIGHEST && !(spares_worms && over_a_worm(match, kind, at_x, foot - up))) {
                    return {.x = at_x, .y = foot - up};
                }
            }
        }
    }

    return {.x = x, .y = foot};
}

}  // namespace

void set_down_vehicles(MatchState& match, const std::vector<std::int32_t>& keys, std::int32_t guns) {
    const ObjectId launcher = find_registered(match.objects, 0, RegistryKind::LAUNCHER);
    const std::vector<VehicleKind> vehicles = kinds_of(match.setup.bt.vehicles, false);
    const std::vector<VehicleKind> mounted = kinds_of(match.setup.bt.vehicles, true);
    std::vector<VehicleKind> vehicles_left;
    std::vector<VehicleKind> mounted_left;
    for (std::ptrdiff_t index = 0; index < std::ssize(keys); ++index) {
        const bool gun = index >= std::ssize(keys) - guns;
        const std::vector<VehicleKind>& all = gun ? mounted : vehicles;
        if (all.empty()) {
            continue;
        }

        const VehicleKind kind = deal(match, gun ? mounted_left : vehicles_left, all);
        const std::int32_t key = keys[static_cast<std::size_t>(index)];
        const Spot spot = roomy_spot(match, kind, key >> 16, key & 0xFFFF);
        construct_vehicle(match, launcher, kind, Fixed::from_int(spot.x), Fixed::from_int(spot.y), false);
    }
}

bool drop_vehicle(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const VehicleSetup& setup = match.setup.bt.vehicles;
    if (setup.drop_percent <= 0 || draw_below(match, HUNDRED) >= static_cast<std::uint32_t>(setup.drop_percent) ||
        vehicles_in_play(match) >= FULL_MAP) {
        return false;
    }

    // What the map starts with is what the sky sends: either, if it is all
    // from the sky.
    std::vector<VehicleKind> kinds;
    if (setup.vehicles > 0 || setup.guns <= 0) {
        kinds = kinds_of(setup, false);
    }

    if (setup.guns > 0 || setup.vehicles <= 0) {
        std::ranges::copy(kinds_of(setup, true), std::back_inserter(kinds));
    }

    if (kinds.empty()) {
        return false;
    }

    const VehicleKind kind = kinds[draw_below(match, kinds.size())];
    const std::optional<DropPoint> point = find_drop_point(match, true, true);
    if (!point) {
        return false;
    }

    const ObjectId launcher = find_registered(match.objects, 0, RegistryKind::LAUNCHER);
    construct_vehicle(match, launcher, kind, point->x, match.setup.has_border ? point->y : Fixed::from_int(DROP_HEIGHT),
                      !match.setup.has_border);
    match.objects.get<Manager>(match.objects.root()).turn.drop_announced = 1;
    hold_physics(match, HELD_FRAMES);
    return true;
}

}  // namespace wh::sim
