// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/places.hh>

#include <world/entities.hh>
#include <world/line.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>

namespace wh::sim {

namespace {

using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_sub;

constexpr std::int32_t PIXEL = 0x10000;

// Danger falls off over 256 pixels.
constexpr std::int32_t DANGER_REACH = 0x1000000;
constexpr std::int32_t DYING_WORM_WEIGHT = 8;
constexpr std::int32_t OWN_WORM_WEIGHT = 2;
constexpr std::int32_t ARMED_MINE_WEIGHT = 10;
constexpr std::int32_t MINE_WEIGHT = 3;
constexpr std::int32_t PROJECTILE_WEIGHT = 10;
constexpr std::int32_t OIL_DRUM_WEIGHT = 4;
constexpr std::int32_t HEIGHT_WEIGHT = 20;
constexpr std::int32_t WATER_RISK_DIVISOR = 100;

// The water risk's measures.
constexpr std::int32_t IN_WATER = 0x13333;
constexpr std::int32_t NO_FALL = 0x3333;
constexpr std::int32_t RISK_STEPS = 0x100;

// A walker that hugs the ground has a 5 by 5 body; a step climbs or settles
// up to 5 pixels.
constexpr std::int32_t BODY_REACH = 2;
constexpr std::int32_t STEP_REACH = 5;

constexpr std::int32_t CRATE_REACH = 0x1C0000;  // 28 pixels

const EntityBlock& entity_block(const MatchState& match, ObjectId id) { return entity_of(match, id)->block; }

// What a mine answers the computer: whether it is a dud, and whether it is
// set off or arming. Anything else in the mines' list answers 0 to both.
std::int32_t mine_dud(const MatchState& match, ObjectId id) {
    const auto* const mine = std::get_if<Mine>(&match.objects.at(id).kind);
    return mine == nullptr ? 0 : mine->block.dud;
}

bool mine_armed(const MatchState& match, ObjectId id) {
    const auto* const mine = std::get_if<Mine>(&match.objects.at(id).kind);
    return mine != nullptr && (mine->block.set_off != 0 || mine->block.arm_ms != 0);
}

// A worm with no health left, by its team's record.
bool worm_dying(const MatchState& match, ObjectId id) {
    const WormBlock& worm = match.objects.get<Worm>(id).block;
    return match.data.teams.teams.at(static_cast<std::size_t>(worm.team) - 1)
               .worms.at(static_cast<std::size_t>(worm.slot) - 1)
               .health == 0;
}

// The landscape at a pixel, around a walker's body: the edge of the 5 by 5
// box centred on (x, y), its top-left corner left out, in this order.
bool body_edge_solid(const MatchState& match, std::int32_t x, std::int32_t y) {
    struct Offset {
        std::int32_t x;
        std::int32_t y;
    };

    static constexpr std::array<Offset, 15> EDGE{{{-1, -2},
                                                  {0, -2},
                                                  {1, -2},
                                                  {2, -2},
                                                  {-2, -1},
                                                  {2, -1},
                                                  {-2, 0},
                                                  {2, 0},
                                                  {-2, 1},
                                                  {2, 1},
                                                  {-2, 2},
                                                  {-1, 2},
                                                  {0, 2},
                                                  {1, 2},
                                                  {2, 2}}};
    return std::ranges::any_of(EDGE, [&](const Offset& at) { return landscape_solid(match, x + at.x, y + at.y); });
}

bool body_blocked(const MatchState& match, std::int32_t x, std::int32_t y) {
    return landscape_solid(match, x - BODY_REACH, y - BODY_REACH) || body_edge_solid(match, x, y);
}

// Whether the body one pixel lower stands on something.
bool body_standing(const MatchState& match, std::int32_t x, std::int32_t y) {
    return landscape_solid(match, x - BODY_REACH, y - 1) || body_edge_solid(match, x, y + 1);
}

// One step of the walker along the ground, `dx` across: it climbs up to 5
// pixels (1), settles up to 5 (1), or meets a wall (0); falling further it
// moves across only, and gives -1 less the pixels it would fall, measured
// to the water at most.
std::int32_t ground_step(const MatchState& match, std::int32_t& x, std::int32_t& y, std::int32_t dx) {
    const std::int32_t to_x = x + dx;
    if (body_blocked(match, to_x, y)) {
        for (std::int32_t climbed = 1; climbed <= STEP_REACH; ++climbed) {
            if (!body_blocked(match, to_x, y - climbed)) {
                x = to_x;
                y -= climbed;
                return 1;
            }
        }

        return 0;
    }

    for (std::int32_t settled = 0; settled < STEP_REACH; ++settled) {
        if (body_standing(match, to_x, y + settled)) {
            x = to_x;
            y += settled;
            return 1;
        }
    }

    // WA.exe tests the box's top-left pixel before each pixel of the fall
    // too; the settling, then the box one pixel up, has always tested it.
    std::int32_t fall_y = y;
    std::int32_t result = -1;
    while (fall_y <= match.data.frame.water_level) {
        ++fall_y;
        if (body_edge_solid(match, to_x, fall_y)) {
            break;
        }

        --result;
    }

    x = to_x;
    return result;
}

}  // namespace

bool danger_present(const MatchState& match, ObjectId worm) {
    for (const ObjectId id : match.world.entities.slots()) {
        if (id == NO_OBJECT || id == worm) {
            continue;
        }

        switch (entity_block(match, id).layer) {
        case Layer::STANDING_WORMS:
            if (worm_dying(match, id)) {
                return true;
            }

            break;
        case Layer::MINES:
            if (mine_armed(match, id)) {
                return true;
            }

            break;
        case Layer::PROJECTILES:
            return true;
        default:
            break;
        }
    }

    return false;
}

std::int32_t place_score(const MatchState& match, const ComputerBlock& block, ObjectId worm, std::int32_t level,
                         std::int32_t x, std::int32_t y) {
    const auto slots = match.world.entities.slots();
    if (std::ranges::all_of(slots, [](ObjectId id) { return id == NO_OBJECT; })) {
        return 0;
    }

    std::int32_t danger = 0;

    for (const ObjectId id : slots) {
        if (id == NO_OBJECT || id == worm) {
            continue;
        }

        const EntityBlock& entity = entity_block(match, id);
        const std::int32_t distance =
            wrapping_add(wrapping_abs(wrapping_sub(x, entity.x.raw())), wrapping_abs(wrapping_sub(y, entity.y.raw())));
        std::int32_t nearness = std::clamp(wrapping_sub(DANGER_REACH, distance), 0, DANGER_REACH);
        switch (entity.layer) {
        case Layer::STANDING_WORMS:
            if (worm_dying(match, id)) {
                danger = wrapping_sub(danger, (nearness * DYING_WORM_WEIGHT) >> 16);
            } else {
                if (static_cast<std::int32_t>(match.objects.get<Worm>(id).block.team) == block.team) {
                    nearness *= OWN_WORM_WEIGHT;
                }

                danger = wrapping_sub(danger, nearness >> 16);
            }

            break;
        case Layer::MINES:
            if (mine_dud(match, id) == 0) {
                if (mine_armed(match, id)) {
                    nearness *= ARMED_MINE_WEIGHT;
                }

                danger = wrapping_sub(danger, MINE_WEIGHT * (nearness >> 16));
            }

            break;
        case Layer::PROJECTILES:
            danger = wrapping_sub(danger, PROJECTILE_WEIGHT * (nearness >> 16));
            break;
        case Layer::OIL_DRUMS:
        case Layer::VEHICLES:
            danger = wrapping_sub(danger, OIL_DRUM_WEIGHT * (nearness >> 16));
            break;
        default:
            break;
        }
    }

    const std::int32_t left = water_risk(match, x >> 16, y >> 16, -1);
    const std::int32_t right = water_risk(match, x >> 16, y >> 16, 1);
    return wrapping_add((wrapping_sub(level, y) >> 16) * HEIGHT_WEIGHT - (left + right) / WATER_RISK_DIVISOR, danger);
}

std::int32_t water_risk(const MatchState& match, std::int32_t x, std::int32_t y, std::int32_t direction) {
    const std::int32_t water = match.data.frame.water_level;
    if (y < water) {
        while (!body_standing(match, x, y)) {
            ++y;
            if (y >= water) {
                break;
            }
        }
    }

    if (y >= water) {
        return IN_WATER;
    }

    for (std::int32_t step = 0; step < RISK_STEPS; ++step) {
        const std::int32_t moved = ground_step(match, x, y, direction);
        if (moved == 0) {
            return 0;
        }

        if (moved < 0) {
            y += -1 - moved;
            if (y >= water) {
                return ((RISK_STEPS - step) << 16) / RISK_STEPS + NO_FALL;
            }
        }
    }

    return NO_FALL;
}

std::int32_t pick_spot(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                       std::span<const ComputerSpot> spots, std::int32_t target_x, std::int32_t target_y,
                       std::uint32_t flags) {
    const EntityBlock& at = entity_block(match, worm);
    const std::int32_t worm_x = at.x.raw();
    const std::int32_t worm_y = at.y.raw();
    bool found = false;
    std::int32_t best = 0;
    std::int32_t picked = -1;

    for (std::size_t index = 0; index < spots.size(); ++index) {
        const std::int32_t x = spots[index].x * PIXEL;
        const std::int32_t y = spots[index].y * PIXEL;
        if ((flags & KEEP_TO_TARGET_SIDE) != 0 &&
            ((worm_x < target_x && x > target_x) || (worm_x > target_x && x < target_x))) {
            continue;
        }

        std::int32_t score = place_score(match, block, worm, worm_y, x, y);
        if ((flags & FAR_FROM_TARGET) != 0) {
            const std::int32_t off =
                wrapping_add(wrapping_abs(wrapping_sub(x, target_x)), wrapping_abs(wrapping_sub(y, target_y)));
            score = wrapping_add(score, math::wrapping_mul(2, off));
        }

        if (!found || score > best) {
            found = true;
            best = score;
            picked = static_cast<std::int32_t>(index);
        }
    }

    return picked;
}

std::optional<std::int32_t> spot_near_crate(const MatchState& match, const ComputerBlock& block) {
    std::optional<std::int32_t> nearest;
    std::int32_t best = 0;

    for (std::int32_t index = 0; index < block.spot_count; ++index) {
        const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(index));
        const std::optional<std::int32_t> distance = nearest_in_layers(
            match, spot.x * PIXEL, spot.y * PIXEL, layer_bit(Layer::CRATES) | layer_bit(Layer::UNKNOWN_12));
        if (!distance) {
            return std::nullopt;
        }

        if (*distance <= CRATE_REACH && (!nearest || *distance < best)) {
            nearest = index;
            best = *distance;
        }
    }

    return nearest;
}

std::optional<std::int32_t> nearest_in_layers(const MatchState& match, std::int32_t x, std::int32_t y,
                                              std::uint32_t layers) {
    std::optional<std::int32_t> nearest;

    for (const ObjectId id : match.world.entities.slots()) {
        if (id == NO_OBJECT) {
            continue;
        }

        const EntityBlock& entity = entity_block(match, id);
        const auto layer = static_cast<std::uint32_t>(entity.layer) % 32U;
        if (((layers >> layer) & 1U) == 0) {
            continue;
        }

        const std::int32_t distance =
            wrapping_add(wrapping_abs(wrapping_sub(x, entity.x.raw())), wrapping_abs(wrapping_sub(y, entity.y.raw())));
        if (!nearest || distance < *nearest) {
            nearest = distance;
        }
    }

    return nearest;
}

}  // namespace wh::sim
