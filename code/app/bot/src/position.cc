// SPDX-License-Identifier: GPL-3.0-or-later
// How well a worm stands, read off the collision mask.
#include <wh/bot/position.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/vehicle_plans.hh>
#include <wh/bot/way_field.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/state/vehicle_kind.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wh::bot {

namespace {

// The pixels around each end of a line that land may touch.
constexpr std::int32_t END_PIXELS = 12;
// A line is read every this many pixels.
constexpr std::int32_t LINE_STEP = 2;
// The roof is looked for from just above the worm's head.
constexpr std::int32_t HEAD_PIXELS = 12;
constexpr std::int32_t BITS_A_BYTE = 8;

}  // namespace

bool land_at(const sim::MatchState& state, Place place) {
    const sim::CollisionMask& mask = state.landscape.mask;
    if (place.x < 0 || place.y < 0 || place.x >= mask.width || place.y >= mask.height) {
        return false;
    }

    const std::size_t at =
        (static_cast<std::size_t>(place.y) * mask.stride) + static_cast<std::size_t>(place.x / BITS_A_BYTE);
    return at < mask.rows.size() && ((mask.rows[at] >> (place.x % BITS_A_BYTE)) & 1U) != 0;
}

bool clear_between(const sim::MatchState& state, Place from, Place to) {
    const std::int32_t length = distance(from, to);
    if (length <= 2 * END_PIXELS) {
        return true;
    }

    for (std::int32_t along = END_PIXELS; along < length - END_PIXELS; along += LINE_STEP) {
        const Place here{.x = from.x + ((to.x - from.x) * along / length),
                         .y = from.y + ((to.y - from.y) * along / length)};
        if (land_at(state, here)) {
            return false;
        }
    }

    return true;
}

std::vector<std::int32_t> seen_by(const sim::MatchState& state, Turn turn) {
    std::vector<std::int32_t> seers(state.data.teams.team_count);
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0) {
        return seers;
    }

    const Place at = place_of(*worm);
    for (std::uint32_t team = 1; team <= state.data.teams.team_count; ++team) {
        for (std::uint32_t slot = 1; !same_side(state, team, turn.team) && slot <= MOST_WORMS; ++slot) {
            const sim::Worm* const enemy = worm_of(state, team, slot);
            if (enemy != nullptr && health_of(state, team, slot) > 0 &&
                distance(at, place_of(*enemy)) < EXPOSED_RANGE && clear_between(state, at, place_of(*enemy))) {
                ++seers[team - 1];
            }
        }
    }

    return seers;
}

std::int64_t exposure_value(const sim::MatchState& state, Turn turn) {
    const std::vector<std::int32_t> seers = seen_by(state, turn);
    const std::vector<std::int32_t> alive = alive_worms(state);
    std::int64_t value = 0;
    for (std::size_t team = 0; team < seers.size(); ++team) {
        // The turns the team's worms that see it play before it plays again.
        if (seers[team] > 0) {
            value -= std::min(EXPOSED_VALUE * seers[team] * alive.at(turn.team - 1) / alive[team], EXPOSED_VALUE);
        }
    }

    // A vehicle takes half of what hits it, and its worm is not knocked away.
    const sim::Vehicle* const vehicle = vehicle_ridden(state, turn);
    return vehicle != nullptr && !sim::mounted_gun(vehicle->block.kind) ? value / 2 : value;
}

std::int64_t setup_value(const sim::MatchState& state, Turn turn) {
    const std::vector<std::int32_t> seers = seen_by(state, turn);
    return std::ranges::any_of(seers, [](std::int32_t count) { return count > 0; })
               ? SETUP_VALUE / alive_worms(state).at(turn.team - 1)
               : 0;
}

std::int64_t shelter_value(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0) {
        return 0;
    }

    const Place at = place_of(*worm);
    const std::vector<Place> others = enemies(state, turn.team);
    if (others.empty()) {
        return 0;
    }

    std::int64_t value = exposure_value(state, turn);
    for (std::int32_t up = HEAD_PIXELS; up <= ROOF_HEIGHT; up += LINE_STEP) {
        if (land_at(state, {.x = at.x, .y = at.y - up})) {
            value += ROOF_VALUE;
            break;
        }
    }

    const std::int32_t above_water = state.data.frame.water_level - at.y;
    if (above_water < WATER_MARGIN) {
        value -= static_cast<std::int64_t>(WATER_MARGIN - std::max(above_water, 0)) * WATER_POINT;
    }

    return value;
}

std::int64_t cover_value(const sim::MatchState& state, Turn turn) {
    return shelter_value(state, turn) + distance_value(state, turn);
}

std::int64_t position_value(const sim::MatchState& state, Turn turn) {
    return shelter_value(state, turn) + setup_value(state, turn) + approach_value(state, turn);
}

std::int64_t danger_value(const sim::MatchState& state, std::uint32_t team) {
    std::int64_t value = 0;
    for (const Place enemy : enemies(state, team)) {
        const std::int32_t above = state.data.frame.water_level - enemy.y;
        value += DANGER_POINT * std::clamp(DANGER_RANGE - above, 0, DANGER_RANGE);
    }

    return value;
}

std::int64_t hazard_value(const sim::MatchState& state, std::span<const sim::BtHazard> hazards, std::uint32_t team) {
    std::int64_t value = 0;
    for (std::uint32_t other = 1; other <= state.data.teams.team_count; ++other) {
        const bool own = same_side(state, other, team);
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            const sim::Worm* const worm = worm_of(state, other, slot);
            if (worm == nullptr || health_of(state, other, slot) <= 0) {
                continue;
            }

            const Place at = place_of(*worm);
            for (const sim::BtHazard& hazard : hazards) {
                const Place middle{.x = hazard.x, .y = hazard.y};
                if (distance(at, middle) > hazard.reach) {
                    continue;
                }

                if (hazard.kind == sim::BtHazardKind::BLACK_HOLE) {
                    value += own ? -HOLE_OWN_VALUE : HOLE_ENEMY_VALUE;
                } else if (!same_side(state, hazard.team, other) && clear_between(state, middle, at)) {
                    // A gun of a third side, or one the land started with,
                    // is no help against the enemy.
                    value += own ? -SENTRY_OWN_VALUE : same_side(state, hazard.team, team) ? SENTRY_ENEMY_VALUE : 0;
                }
            }
        }
    }

    return value;
}

std::int64_t distance_value(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    const std::vector<Place> others = enemies(state, turn.team);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0 || others.empty()) {
        return 0;
    }

    return -static_cast<std::int64_t>(std::max(nearest(place_of(*worm), others) - FAR_FROM_FIGHT, 0) / APPROACH_PIXELS);
}

std::int64_t approach_value(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0) {
        return 0;
    }

    const std::vector<Place> others = enemies(state, turn.team);
    if (others.empty()) {
        return 0;
    }

    const Place at = place_of(*worm);
    const DugWay way = dug_way(state, at, others).value_or(DugWay{.open = nearest(at, others)});
    return -static_cast<std::int64_t>((std::max(way.open - FAR_FROM_FIGHT, 0) + (way.land * LAND_PIXEL)) /
                                      APPROACH_PIXELS);
}

}  // namespace wh::bot
