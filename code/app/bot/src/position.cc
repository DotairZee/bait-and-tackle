// SPDX-License-Identifier: GPL-3.0-or-later
// How well a worm stands, read off the collision mask.
#include <wh/bot/position.hh>

#include <wh/bot/match_facts.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

std::int64_t exposure_value(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0) {
        return 0;
    }

    const Place at = place_of(*worm);
    std::int64_t value = 0;
    for (const Place enemy : enemies(state, turn.team)) {
        if (distance(at, enemy) < EXPOSED_RANGE && clear_between(state, at, enemy)) {
            value -= EXPOSED_VALUE;
        }
    }

    return value;
}

std::int64_t setup_value(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0) {
        return 0;
    }

    const Place at = place_of(*worm);
    const std::vector<Place> others = enemies(state, turn.team);
    return std::ranges::any_of(others,
                               [&state, at](Place enemy) {
                                   return distance(at, enemy) < EXPOSED_RANGE && clear_between(state, at, enemy);
                               })
               ? SETUP_VALUE
               : 0;
}

std::int64_t position_value(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr || health_of(state, turn.team, turn.worm) <= 0) {
        return 0;
    }

    const Place at = place_of(*worm);
    const std::vector<Place> others = enemies(state, turn.team);
    if (others.empty()) {
        return 0;
    }

    std::int64_t value = exposure_value(state, turn) + setup_value(state, turn);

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

    return value + approach_value(state, turn);
}

std::int64_t danger_value(const sim::MatchState& state, std::uint32_t team) {
    std::int64_t value = 0;
    for (const Place enemy : enemies(state, team)) {
        const std::int32_t above = state.data.frame.water_level - enemy.y;
        value += DANGER_POINT * std::clamp(DANGER_RANGE - above, 0, DANGER_RANGE);
    }

    return value;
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

    const std::int32_t away = nearest(place_of(*worm), others);
    return away > FAR_FROM_FIGHT ? -static_cast<std::int64_t>((away - FAR_FROM_FIGHT) / APPROACH_PIXELS) : 0;
}

}  // namespace wh::bot
