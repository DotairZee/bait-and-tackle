// SPDX-License-Identifier: GPL-3.0-or-later
// How the bot uses Bait & Tackle's vehicles and mounted guns.
#include <wh/bot/vehicle_plans.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/vehicle_kind.hh>
#include <wh/sim/vehicles.hh>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iterator>
#include <numbers>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

using sim::VehicleKind;

// The frames after climbing in before the first key.
constexpr std::int32_t SEATED = 4;
// The enemy worms a vehicle is used against, the nearest first, and how far
// off one is worth driving, flying or boring to.
constexpr std::size_t MOST_TARGETS = 4;
constexpr std::int32_t FARTHEST_DRIVE = 500;
constexpr std::int32_t FARTHEST_FLIGHT = 1100;
constexpr std::int32_t FARTHEST_BORE = 380;
// The mounted guns' ranges.
constexpr std::int32_t GUN_REACH = 1000;
constexpr std::int32_t FLAME_REACH = 260;
constexpr std::int32_t BEAM_REACH = 2000;
// The Tank's gun and the Mortar's are tried at every so many degrees.
constexpr std::int32_t LOB_STEP = 10;
constexpr std::int32_t TANK_LOWEST = 0;
constexpr std::int32_t TANK_HIGHEST = 70;
constexpr std::int32_t MORTAR_LOWEST = 35;
constexpr std::int32_t MORTAR_HIGHEST = 85;
// The flames fall as they go: they are aimed this much above the line too.
constexpr std::int32_t FLAME_LIFT = 8;

// How near a drive ends; the frames it has, some and as many a pixel in
// hundredths, never more than the last.
constexpr std::int32_t NEAR = 5;
constexpr std::int32_t DRIVE_LEAST = 120;
constexpr std::int32_t DRIVE_PIXEL = 110;
constexpr std::int32_t DRIVE_MOST = 700;
constexpr std::int32_t HUNDREDTHS = 100;
// The Mech brings its fists down ahead of it, and the blast throws a worm
// away from it that is just past them. The Rocket Car strikes what is beside
// it. The Drillboat's drill leads.
constexpr std::int32_t SLAM_AHEAD = 48;
constexpr std::int32_t FLIP_AHEAD = 38;
constexpr std::int32_t BORE_AHEAD = 95;
// The Mech's leap onto a worm: from so far off, with the arrow held, falling
// on it so many frames after the key.
constexpr std::int32_t POUND_FROM = 95;
constexpr std::int32_t POUND_LEAP = 48;
// The Helicopter climbs so far above what is between it and the worm, fires
// from so far above the worm, and stays over it while its gun runs.
constexpr std::int32_t FLIGHT_CLEARANCE = 90;
constexpr std::int32_t FIRES_FROM = 85;
constexpr std::int32_t FLIGHT_LOOSE = 45;
constexpr std::int32_t FLIGHT_NEAR = 16;
constexpr std::int32_t FLIGHT_FRAMES_EACH = 450;
constexpr std::int32_t HOVER_FRAMES = 110;
// The land under a flight is read every so many pixels.
constexpr std::int32_t COLUMN_STEP = 16;
// The Drillboat's drill runs so long at most.
constexpr std::int32_t BORE_FRAMES = 360;

// How the Helicopter is steered: where it will be, counting so many frames of
// its speed and so many frames squared of its rotor's push, is brought to
// where it should be; and how slow is still.
constexpr double SPEED_LEAD = 22.0;
constexpr double PUSH_LEAD = 420.0;
constexpr double STILL = 1.6;
constexpr std::int32_t LEVEL_WITHIN = 12;
// The Drillboat steers its drill when the worm is this far off its line.
constexpr double BORE_OFF = 0.06;
constexpr double HALF_CIRCLE = 0x8000;

[[nodiscard]] Place middle_of(const sim::Vehicle& vehicle) {
    return {.x = vehicle.entity.block.x.whole(), .y = vehicle.entity.block.y.whole()};
}

[[nodiscard]] double pixels(math::Fixed value) { return static_cast<double>(value.raw()) / math::Fixed::ONE_RAW; }

[[nodiscard]] double pixels(std::int32_t raw) { return static_cast<double>(raw) / math::Fixed::ONE_RAW; }

[[nodiscard]] Step climb() { return tap(Key::E); }

// Driven to `place`, to within `within` pixels.
[[nodiscard]] Step drive(const sim::Vehicle& vehicle, Place place, std::int32_t within = NEAR) {
    const std::int32_t far = std::abs(place.x - middle_of(vehicle).x);
    return {.what = Do::DRIVE,
            .a = place.x,
            .b = place.y,
            .frames = std::min(DRIVE_LEAST + (far * DRIVE_PIXEL / HUNDREDTHS), DRIVE_MOST),
            .within = within};
}

[[nodiscard]] Step fly(Place place, std::int32_t within) {
    return {.what = Do::DRIVE, .a = place.x, .b = place.y, .frames = FLIGHT_FRAMES_EACH, .within = within};
}

// Kept at `place` for `frames`.
[[nodiscard]] Step stay(Place place, std::int32_t frames) {
    return {.what = Do::DRIVE, .a = place.x, .b = place.y, .frames = frames, .within = 0};
}

// The highest land from one column to another, or `lowest` with none above it.
[[nodiscard]] std::int32_t land_top(const sim::MatchState& state, std::int32_t from, std::int32_t to,
                                    std::int32_t lowest) {
    std::int32_t top = lowest;
    for (std::int32_t x = std::min(from, to); x <= std::max(from, to); x += COLUMN_STEP) {
        for (std::int32_t y = top - 1; y >= 0; --y) {
            top = land_at(state, {.x = x, .y = y}) ? y : top;
        }
    }

    return top;
}

// The plans of one vehicle as they are gathered, each begun by climbing in
// unless the worm sits in it.
class Gathered {
public:
    Gathered(const sim::Vehicle& vehicle, bool seated) : vehicle_(vehicle), seated_(seated) {}

    void add(std::vector<Step> steps, std::string words, Use use = Use::IN_PLACE) {
        VehiclePlan& made = plans_.emplace_back();
        made.weapon = sim::weapon_of(vehicle_.block.kind);
        made.use = use;
        made.plan.words = std::format("{}{}", seated_ ? "" : "climb in, ", words);
        if (!seated_) {
            made.plan.steps = {climb(), wait(SEATED)};
        }

        std::ranges::move(steps, std::back_inserter(made.plan.steps));
    }

    [[nodiscard]] const sim::Vehicle& vehicle() const { return vehicle_; }

    [[nodiscard]] std::vector<VehiclePlan> take() { return std::move(plans_); }

private:
    const sim::Vehicle& vehicle_;
    bool seated_;
    std::vector<VehiclePlan> plans_;
};

// Where the gun of `vehicle` turns once it faces `way`.
[[nodiscard]] Place gun_facing(const sim::Vehicle& vehicle, std::int32_t way) {
    sim::Vehicle turned = vehicle;
    turned.block.facing = way;
    const sim::VehiclePoint gun = sim::vehicle_gun(turned);
    return {.x = gun.x.whole(), .y = gun.y.whole()};
}

[[nodiscard]] std::int32_t degrees_up(Place from, Place to) {
    constexpr double HALF_TURN = 180.0;
    return static_cast<std::int32_t>(
        std::lround(std::atan2(static_cast<double>(from.y - to.y), static_cast<double>(std::abs(to.x - from.x))) *
                    HALF_TURN / std::numbers::pi));
}

[[nodiscard]] std::vector<Step> fired_at(std::int32_t way, std::int32_t degrees) {
    return {face(way), wait(KEY_GAP), aim(AIM_LEVEL + (degrees * AIM_DEGREE)), tap(Key::SPACE)};
}

// A gun that fires straight, at `enemy`.
void straight_at(Gathered& plans, const sim::MatchState& state, Place enemy) {
    const sim::Vehicle& vehicle = plans.vehicle();
    const VehicleKind kind = vehicle.block.kind;
    const std::int32_t way = enemy.x < middle_of(vehicle).x ? -1 : 1;
    const Place gun = gun_facing(vehicle, way);
    const bool flames = kind == VehicleKind::FLAMETHROWER;
    const std::int32_t range = flames ? FLAME_REACH : kind == VehicleKind::DUBSTEP_GUN ? BEAM_REACH : GUN_REACH;
    // The Dubstep Gun's beam goes through whatever is in its way.
    if (distance(gun, enemy) > range || (kind != VehicleKind::DUBSTEP_GUN && !clear_between(state, gun, enemy))) {
        return;
    }

    const std::int32_t degrees = degrees_up(gun, enemy);
    plans.add(fired_at(way, degrees), std::format("fire at the worm at {} {}", enemy.x, enemy.y));
    if (flames) {
        plans.add(fired_at(way, degrees + FLAME_LIFT), std::format("fire above the worm at {} {}", enemy.x, enemy.y));
    }
}

// The Tank's shells and the Mortar's bombs, both ways.
void lobbed(Gathered& plans, std::int32_t lowest, std::int32_t highest) {
    for (const std::int32_t way : {-1, 1}) {
        for (std::int32_t degrees = lowest; degrees <= highest; degrees += LOB_STEP) {
            plans.add(fired_at(way, degrees), std::format("fire {} {:+}°", way_name(way), degrees), Use::SHOT);
        }
    }
}

// The Helicopter up, across above the land and down over `enemy`, its gun
// fired straight down from there.
void flown_over(Gathered& plans, const sim::MatchState& state, Place enemy) {
    const Place from = middle_of(plans.vehicle());
    const std::int32_t high =
        land_top(state, from.x, enemy.x, std::min(from.y, enemy.y - FIRES_FROM)) - FLIGHT_CLEARANCE;
    const Place over{.x = enemy.x, .y = enemy.y - FIRES_FROM};
    plans.add({fly({.x = from.x, .y = high}, FLIGHT_LOOSE), fly({.x = enemy.x, .y = high}, FLIGHT_LOOSE),
               fly(over, FLIGHT_NEAR), tap(Key::SPACE), stay(over, HOVER_FRAMES)},
              std::format("fly over the worm at {} {}", enemy.x, enemy.y));
}

// One that drives up to `enemy` from the side it is thrown `way` from.
void driven_at(Gathered& plans, Place enemy, std::int32_t way) {
    const sim::Vehicle& vehicle = plans.vehicle();
    const std::string worm = std::format("the worm at {} {} {}", enemy.x, enemy.y, way_name(way));
    const auto up_to = [&](std::int32_t short_of) {
        return drive(vehicle, {.x = enemy.x - (way * short_of), .y = enemy.y});
    };
    switch (vehicle.block.kind) {
    case VehicleKind::MECH:
        plans.add({up_to(SLAM_AHEAD), face(way), wait(KEY_GAP), tap(Key::SPACE)}, std::format("slam {}", worm));
        plans.add(
            {up_to(POUND_FROM), keys(way < 0 ? ARROW_LEFT : ARROW_RIGHT, POUND_LEAP, Key::RETURN), tap(Key::SPACE)},
            std::format("leap on {}", worm));
        return;
    case VehicleKind::DRILL_BOAT:
        plans.add({up_to(BORE_AHEAD), face(way), wait(KEY_GAP), tap(Key::SPACE), stay(enemy, BORE_FRAMES)},
                  std::format("drive up and drill {}", worm));
        return;
    default:
        plans.add({up_to(FLIP_AHEAD), face(way), wait(KEY_GAP), tap(Key::SPACE)}, std::format("ram {}", worm));
        return;
    }
}

// The Drillboat through the land straight at `enemy`.
void bored_at(Gathered& plans, Place enemy) {
    const std::int32_t way = enemy.x < middle_of(plans.vehicle()).x ? -1 : 1;
    if (distance(middle_of(plans.vehicle()), enemy) <= FARTHEST_BORE) {
        plans.add({face(way), wait(KEY_GAP), tap(Key::SPACE), stay(enemy, BORE_FRAMES)},
                  std::format("drill to the worm at {} {}", enemy.x, enemy.y));
    }
}

[[nodiscard]] std::vector<VehiclePlan> plans_in(const sim::MatchState& state, const sim::Vehicle& vehicle, Turn turn,
                                                bool seated) {
    Gathered plans(vehicle, seated);
    const Place from = middle_of(vehicle);
    std::vector<Place> targets = enemies(state, turn.team);
    std::ranges::stable_sort(targets, {}, [from](Place enemy) { return distance(from, enemy); });
    targets.resize(std::min(targets.size(), MOST_TARGETS));
    if (vehicle.block.kind == VehicleKind::TANK) {
        lobbed(plans, TANK_LOWEST, TANK_HIGHEST);
        return plans.take();
    }

    if (vehicle.block.kind == VehicleKind::MORTAR) {
        lobbed(plans, MORTAR_LOWEST, MORTAR_HIGHEST);
        return plans.take();
    }

    for (const Place enemy : targets) {
        if (sim::mounted_gun(vehicle.block.kind)) {
            straight_at(plans, state, enemy);
        } else if (vehicle.block.kind == VehicleKind::HELICOPTER) {
            if (distance(from, enemy) <= FARTHEST_FLIGHT) {
                flown_over(plans, state, enemy);
            }
        } else {
            if (vehicle.block.kind == VehicleKind::DRILL_BOAT) {
                bored_at(plans, enemy);
            }

            for (const std::int32_t way : {-1, 1}) {
                if (std::abs(from.x - enemy.x) <= FARTHEST_DRIVE) {
                    driven_at(plans, enemy, way);
                }
            }
        }
    }

    return plans.take();
}

// The Helicopter's arrows: where it is going against where it should be.
[[nodiscard]] std::int32_t flown_to(const sim::MatchState& state, const sim::Vehicle& vehicle, Place place) {
    const sim::EntityBlock& entity = vehicle.entity.block;
    const double weight = pixels(sim::traits_of(vehicle.block.kind).gravity) * pixels(state.world.water.gravity);
    const double across = place.x - pixels(entity.x) - (pixels(entity.speed_x) * SPEED_LEAD) -
                          (pixels(vehicle.block.thrust_x) * PUSH_LEAD);
    const double up = pixels(entity.y) - place.y + (pixels(entity.speed_y) * SPEED_LEAD) -
                      ((pixels(vehicle.block.thrust_y) - weight) * PUSH_LEAD);
    std::int32_t arrows = across < -LEVEL_WITHIN ? ARROW_LEFT : across > LEVEL_WITHIN ? ARROW_RIGHT : 0;
    arrows |= up > 0 ? ARROW_UP : up < -LEVEL_WITHIN ? ARROW_DOWN : 0;
    return arrows;
}

// The drill turned toward the worm, and the boat with it once it is past.
[[nodiscard]] std::int32_t bored_to(const sim::Vehicle& vehicle, Place place) {
    const Place from = middle_of(vehicle);
    const std::int32_t way = vehicle.block.facing;
    const double wanted =
        std::atan2(static_cast<double>(place.y - from.y), std::max(static_cast<double>((place.x - from.x) * way), 1.0));
    const double heading = vehicle.block.heading * std::numbers::pi / HALF_CIRCLE;
    return wanted > heading + BORE_OFF ? ARROW_DOWN : wanted < heading - BORE_OFF ? ARROW_UP : 0;
}

}  // namespace

const sim::Vehicle* vehicle_ridden(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    const sim::ObjectId id = worm == nullptr ? sim::NO_OBJECT : sim::vehicle_of(state, *worm);
    return id == sim::NO_OBJECT ? nullptr : &state.objects.get<sim::Vehicle>(id);
}

sim::ObjectId vehicle_to_take(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (!state.setup.bt.vehicles.any() || worm == nullptr || !sim::may_climb_in(state, *worm)) {
        return sim::NO_OBJECT;
    }

    const sim::ObjectId id = sim::vehicle_in_reach(state, *worm);
    if (id == sim::NO_OBJECT) {
        return id;
    }

    const sim::Worm* const inside = sim::worm_in(state, state.objects.get<sim::Vehicle>(id).block);
    return inside != nullptr && same_side(state, inside->block.team, turn.team) ? sim::NO_OBJECT : id;
}

std::vector<Place> free_vehicles(const sim::MatchState& state) {
    std::vector<Place> places;
    for (const auto& node : state.objects) {
        if (const auto* const vehicle = std::get_if<sim::Vehicle>(&node.kind);
            vehicle != nullptr && !node.removed && !sim::occupied(vehicle->block) && vehicle->block.wrecked == 0) {
            places.push_back(middle_of(*vehicle));
        }
    }

    return places;
}

std::vector<VehiclePlan> vehicle_plans(const sim::MatchState& state, Turn turn) {
    if (const sim::Vehicle* const ridden = vehicle_ridden(state, turn)) {
        return plans_in(state, *ridden, turn, true);
    }

    const sim::ObjectId id = vehicle_to_take(state, turn);
    return id == sim::NO_OBJECT ? std::vector<VehiclePlan>{}
                                : plans_in(state, state.objects.get<sim::Vehicle>(id), turn, false);
}

std::int32_t arrows_to(const sim::MatchState& state, const sim::Vehicle& vehicle, Place place, std::int32_t within) {
    if (vehicle.block.kind == VehicleKind::HELICOPTER) {
        return flown_to(state, vehicle, place);
    }

    if (vehicle.block.action == sim::VehicleAction::DRILL) {
        return bored_to(vehicle, place);
    }

    const std::int32_t off = place.x - middle_of(vehicle).x;
    return off < -within ? ARROW_LEFT : off > within ? ARROW_RIGHT : 0;
}

bool arrived(const sim::Vehicle& vehicle, Place place, std::int32_t within) {
    const Place at = middle_of(vehicle);
    if (std::abs(at.x - place.x) > within) {
        return false;
    }

    const sim::EntityBlock& entity = vehicle.entity.block;
    return vehicle.block.kind == VehicleKind::HELICOPTER
               ? std::abs(at.y - place.y) <= within && std::abs(pixels(entity.speed_x)) <= STILL
               : vehicle.block.falling == 0;
}

}  // namespace wh::bot
