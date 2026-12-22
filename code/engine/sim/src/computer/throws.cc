// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/throws.hh>

#include <computer/places.hh>
#include <computer/shot_picture.hh>
#include <teams/team_records.hh>
#include <world/entities.hh>

#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_sub;

constexpr std::int32_t ONE = Fixed::ONE_RAW;

// Damage of more than this is held to the worm's health.
constexpr std::int32_t SMALL_DAMAGE = 10;
// A worm within 100 pixels of the water's surface counts more, up to twice
// at it; WA.exe holds the extra to twice the damage, which it never reaches.
constexpr std::int32_t WATER_REACH = 0x640000;
constexpr std::int32_t WATER_WEIGHT_DIVISOR = 100;
constexpr std::int32_t MOST_WATER_WEIGHT = 0x20000;
constexpr std::int32_t ALLY_WEIGHT = 3;
constexpr std::int32_t SPARED_WEIGHT = 5;
constexpr std::int32_t REVENGE_WORM_WEIGHT = 3;
constexpr std::int32_t REVENGE_TEAM_WEIGHT = 2;
constexpr std::int32_t PLAYER_TEAM_WEIGHT = 2;
constexpr std::int32_t CAUTION_BIAS = 30;
constexpr std::int32_t CAUTION_DIVISOR = 130;

// A blow reaches 15 pixels below the worm; one that pushes a worm toward
// the side with more water counts twice.
constexpr std::int32_t PUSH_BOTTOM = 15 * ONE;
constexpr std::int32_t WATER_SIDE_WEIGHT = 2;

// The launch's power must be from 0x1999 to 1.0.
constexpr std::uint32_t LEAST_POWER = 0x1999;
constexpr std::uint32_t POWER_RANGE = ONE - LEAST_POWER;
// The roof and a closed border keep a shot 8 pixels inside.
constexpr std::int32_t EDGE = 8;
constexpr std::int32_t DRIFT_DIVISOR = 15;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16);
}

[[nodiscard]] std::int32_t quotient(std::int32_t a, std::int32_t b) {
    const std::optional<std::int32_t> result = math::divide(a, b);
    assert(result.has_value());
    return result.value();
}

// -1, 0 or 1 by the sign.
[[nodiscard]] std::int32_t sign_of(std::int32_t value) {
    if (value < 0) {
        return -1;
    }

    return value > 0 ? 1 : 0;
}

// Whether the team after this one in the roster has a player. WA.exe reads
// the next record's player byte here; after the sixth team that is the low
// byte of the first record's team selector, which is never negative.
[[nodiscard]] bool next_team_has_player(const MatchState& match, std::int32_t team) {
    const auto next = static_cast<std::size_t>(team);
    return next >= ids::team_slots(match.settings.team_count) || next >= match.settings.roster.size() ||
           match.settings.roster[next].player >= 0;
}

}  // namespace

PlanDamage blast_damage(const MatchState& match, const ComputerBlock& block, ObjectId worm, bool skip_own,
                        std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t damage) {
    const EntityBlock& own = match.objects.get<Worm>(worm).entity.block;
    const std::int32_t own_team = block.worm_answer.at(0);
    const std::int32_t own_slot = block.worm_answer.at(1);
    const std::int32_t reach = match.settings.roster.at(static_cast<std::size_t>(own_team) - 1)
                                   .action_radius.at(static_cast<std::size_t>(own_slot) - 1);
    PlanDamage total{.enemy = 0, .own = 0};
    if (radius == 0) {
        return total;
    }

    bool any = false;
    for (const ObjectId id : match.world.entities.slots()) {
        if (id == NO_OBJECT) {
            continue;
        }

        any = true;
        const auto* const other = std::get_if<Worm>(&match.objects.at(id).kind);
        if (other == nullptr || other->entity.block.layer != Layer::STANDING_WORMS || (skip_own && id == worm)) {
            continue;
        }

        const auto team = static_cast<std::int32_t>(other->block.team);
        const auto slot = static_cast<std::int32_t>(other->block.slot);
        const EntityBlock& at = other->entity.block;
        Fixed off_x = Fixed::from_raw(wrapping_sub(at.x.raw(), x));
        Fixed off_y = Fixed::from_raw(wrapping_sub(at.y.raw(), y));
        const std::int32_t distance = math::normalize(off_x, off_y, match.settings.logic_version).raw() >> 16;
        if (distance > radius) {
            continue;
        }

        std::int32_t hurt = wrapping_mul(quotient(wrapping_mul(radius - distance, damage), radius),
                                         static_cast<std::int32_t>(match.data.frame.movement_speed));
        if (hurt <= 0) {
            continue;
        }

        const TeamRecord& record = match.data.teams.teams.at(static_cast<std::size_t>(team) - 1);
        const WormRecord& worm_record = record.worms.at(static_cast<std::size_t>(slot) - 1);
        const std::int32_t health = worm_record.health;
        if (hurt > SMALL_DAMAGE) {
            hurt = std::min(hurt, health);
            if (hurt > SMALL_DAMAGE && hurt > wrapping_mul(health, 3) / 2) {
                hurt = static_cast<std::int32_t>(worm_record.starting_health);
            }
        }

        const std::int32_t water = to_fixed(match.data.frame.water_level);
        const std::int32_t water_weight =
            std::clamp(wrapping_sub(WATER_REACH, wrapping_abs(wrapping_sub(water, at.y.raw()))) / WATER_WEIGHT_DIVISOR,
                       0, MOST_WATER_WEIGHT);
        hurt = wrapping_mul(water_weight + ONE, hurt) >> 16;
        if (record.eliminated != 0) {
            hurt = 0;
        }

        if (alliance_of(match, static_cast<std::uint32_t>(team)) ==
            alliance_of(match, static_cast<std::uint32_t>(block.team))) {
            total.own = wrapping_add(total.own, wrapping_mul(ALLY_WEIGHT, hurt));
            continue;
        }

        const std::int32_t apart = wrapping_add(wrapping_abs(wrapping_sub(own.x.raw(), at.x.raw())),
                                                wrapping_abs(wrapping_sub(own.y.raw(), at.y.raw())));
        if (match.settings.roster.at(static_cast<std::size_t>(team) - 1).spared != 0 ||
            (reach != 0 && (apart >> 16) > reach)) {
            total.own = wrapping_add(total.own, wrapping_mul(SPARED_WEIGHT, hurt));
            continue;
        }

        if (team == block.revenge_team) {
            hurt = wrapping_mul(hurt, slot == block.revenge_worm ? REVENGE_WORM_WEIGHT : REVENGE_TEAM_WEIGHT);
        }

        if (next_team_has_player(match, team)) {
            hurt = wrapping_mul(hurt, PLAYER_TEAM_WEIGHT);
        }

        total.enemy = wrapping_add(total.enemy, hurt);
    }

    if (any) {
        total.own = wrapping_mul(block.skill + CAUTION_BIAS, total.own) / CAUTION_DIVISOR;
    }

    return total;
}

PlanDamage push_damage(const MatchState& match, const ComputerBlock& block, ObjectId worm, std::int32_t x,
                       std::int32_t y, const PushBox& box, std::int32_t damage, std::int32_t facing) {
    const EntityBlock& own = match.objects.get<Worm>(worm).entity.block;
    const std::int32_t own_team = block.worm_answer.at(0);
    const std::int32_t own_slot = block.worm_answer.at(1);
    const std::int32_t reach = match.settings.roster.at(static_cast<std::size_t>(own_team) - 1)
                                   .action_radius.at(static_cast<std::size_t>(own_slot) - 1);
    PlanDamage total{.enemy = 0, .own = 0};

    bool any = false;
    for (const ObjectId id : match.world.entities.slots()) {
        if (id == NO_OBJECT) {
            continue;
        }

        any = true;
        const auto* const other = std::get_if<Worm>(&match.objects.at(id).kind);
        if (id == worm || other == nullptr || other->entity.block.layer != Layer::STANDING_WORMS) {
            continue;
        }

        const EntityBlock& at = other->entity.block;
        if (at.x.raw() < wrapping_add(x, to_fixed(box.left)) || at.y.raw() < wrapping_add(y, to_fixed(box.top)) ||
            at.x.raw() > wrapping_add(x, to_fixed(box.right)) || at.y.raw() > wrapping_add(y, PUSH_BOTTOM)) {
            continue;
        }

        std::int32_t hurt = damage;
        const std::int32_t risk = wrapping_sub(water_risk(match, at.x.raw() >> 16, at.y.raw() >> 16, 1),
                                               water_risk(match, at.x.raw() >> 16, at.y.raw() >> 16, -1));
        if (sign_of(risk) == sign_of(facing)) {
            hurt = wrapping_mul(damage, WATER_SIDE_WEIGHT);
        }

        const auto team = static_cast<std::int32_t>(other->block.team);
        const auto slot = static_cast<std::int32_t>(other->block.slot);
        if (alliance_of(match, static_cast<std::uint32_t>(team)) ==
            alliance_of(match, static_cast<std::uint32_t>(block.team))) {
            total.own = wrapping_add(total.own, wrapping_mul(ALLY_WEIGHT, hurt));
            continue;
        }

        const std::int32_t apart = wrapping_add(wrapping_abs(wrapping_sub(own.x.raw(), at.x.raw())),
                                                wrapping_abs(wrapping_sub(own.y.raw(), at.y.raw())));
        if (match.settings.roster.at(static_cast<std::size_t>(team) - 1).spared != 0 ||
            (reach != 0 && (apart >> 16) > reach)) {
            total.own = wrapping_add(total.own, wrapping_mul(SPARED_WEIGHT, hurt));
            continue;
        }

        if (team == block.revenge_team) {
            hurt = wrapping_mul(hurt, slot == block.revenge_worm ? REVENGE_WORM_WEIGHT : REVENGE_TEAM_WEIGHT);
        }

        if (next_team_has_player(match, team)) {
            hurt = wrapping_mul(hurt, PLAYER_TEAM_WEIGHT);
        }

        total.enemy = wrapping_add(total.enemy, hurt);
    }

    if (any) {
        total.own = wrapping_mul(block.skill + CAUTION_BIAS, total.own) / CAUTION_DIVISOR;
    }

    return total;
}

std::optional<ComputerPlan> plan_throw(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                       const CollisionMask& picture, Weapon weapon, const ThrowAim& aim) {
    // The speed that reaches the point in that many frames, the pull added
    // before each frame's move.
    const std::int32_t pulls = wrapping_mul(aim.frames + 1, aim.frames) / 2;
    const std::int32_t speed_x =
        quotient(wrapping_sub(wrapping_sub(aim.at_x, wrapping_mul(pulls, aim.pull_x)), aim.from_x), aim.frames);
    const std::int32_t speed_y =
        quotient(wrapping_sub(wrapping_sub(aim.at_y, wrapping_mul(pulls, aim.pull_y)), aim.from_y), aim.frames);
    const Launch launch =
        quantize_launch(match, weapon_def(match.setup, weapon), aim.from_x, aim.from_y, speed_x, speed_y);
    if (static_cast<std::uint32_t>(launch.power) - LEAST_POWER > POWER_RANGE || aim.frames < 0) {
        return std::nullopt;
    }

    std::int32_t x = launch.x;
    std::int32_t y = launch.y;
    std::int32_t moving_x = launch.speed_x;
    std::int32_t moving_y = launch.speed_y;
    bool hit = false;
    std::int32_t pixel_x = 0;
    std::int32_t pixel_y = 0;
    std::int32_t flown = 0;
    // At least one frame is flown.
    while (flown <= aim.frames && !hit) {
        moving_y = wrapping_add(moving_y, aim.pull_y);
        moving_x = wrapping_add(moving_x, aim.pull_x);
        hit = trace_hits(picture, x, y, wrapping_add(x, moving_x), wrapping_add(y, moving_y));
        pixel_x = x >> 16;
        pixel_y = y >> 16;
        if (match.setup.has_border && pixel_y <= EDGE) {
            return std::nullopt;
        }

        if (match.settings.roof_without_border &&
            (pixel_x <= EDGE || pixel_x >= match.setup.map_width - EDGE || pixel_y >= match.setup.map_height - EDGE)) {
            return std::nullopt;
        }

        ++flown;
    }

    if (!hit && !aim.lands_anywhere) {
        return std::nullopt;
    }

    // How far it ends from where its launch speed alone would take it.
    const std::int32_t straight_x = wrapping_add(wrapping_mul(launch.speed_x, flown), launch.x) >> 16;
    const std::int32_t straight_y = wrapping_add(wrapping_mul(launch.speed_y, flown), launch.y) >> 16;
    const std::int32_t drift =
        quotient(wrapping_add(wrapping_abs(pixel_x - straight_x), wrapping_abs(pixel_y - straight_y)), flown);

    ComputerPlan plan{};
    plan[PLAN_WEAPON] = std::to_underlying(weapon);
    plan[PLAN_WEAPON_DEF] = plan[PLAN_WEAPON];
    plan[PLAN_KIND] = static_cast<std::int32_t>(PlanKind::THROWN);
    plan[PLAN_SIZE] = aim.radius;
    plan[THROW_DAMAGE] = aim.damage;
    plan[THROW_STEPS] = aim.frames;
    plan[THROW_FLOWN] = flown;
    plan[THROW_FROM_X] = launch.x;
    plan[THROW_FROM_Y] = launch.y;
    plan[THROW_AT_X] = aim.at_x;
    plan[THROW_AT_Y] = aim.at_y;
    plan[THROW_HIT_X] = to_fixed(pixel_x);
    plan[THROW_HIT_Y] = to_fixed(pixel_y);
    plan[THROW_SPEED_X] = launch.speed_x;
    plan[THROW_SPEED_Y] = launch.speed_y;
    plan[PLAN_ANGLE] = launch.angle;
    plan[PLAN_POWER] = launch.power;
    plan[THROW_DRIFT] = to_fixed(drift) / DRIFT_DIVISOR;
    plan[PLAN_FACING] = launch.facing;
    plan[THROW_SPOT] = -1;
    const PlanDamage hurt =
        blast_damage(match, block, worm, false, to_fixed(pixel_x), to_fixed(pixel_y), aim.radius, aim.damage);
    plan[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    plan[PLAN_OWN_DAMAGE] = hurt.own;
    return plan;
}

}  // namespace wh::sim
