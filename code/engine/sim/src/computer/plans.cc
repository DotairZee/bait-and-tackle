// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/plans.hh>

#include <wh/math/angle.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_sub;

constexpr std::int32_t ONE = Fixed::ONE_RAW;

// The power's step, and the slowest launch the worm's keys can make.
constexpr std::int32_t POWER_STEP = 0x369;
constexpr std::int32_t LAUNCH_SCALE = 24;  // a full-power launch flies 24 pixels a frame
constexpr std::int32_t ANGLE_STEPS = 128;  // the aim moves in 128ths of a half turn
constexpr std::int32_t LAUNCH_OFFSET = 14;  // the launchers' shots start this far out

// A logic version below which a plan whose blast has no size faults the
// match as it is compared.
constexpr std::int32_t ZERO_SIZE_FAULTS_BELOW = 0x85;

// The weighing's floor for a thrown shot.
constexpr std::int32_t LEAST_THROW_WEIGHT = 0x1999;
constexpr std::int32_t FLIGHT_FRAMES_WEIGHT = 250;
constexpr std::int32_t RATIO_BIAS = 25;  // added to both damages before their ratio is taken

[[nodiscard]] std::int32_t word(const ComputerPlan& plan, std::size_t index) { return plan.at(index); }

[[nodiscard]] PlanKind kind_of(const ComputerPlan& plan) { return static_cast<PlanKind>(plan.at(PLAN_KIND)); }

// a << 16, wrapping.
[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16);
}

[[nodiscard]] std::int32_t quotient(std::int32_t a, std::int32_t b) {
    const std::optional<std::int32_t> result = math::divide(a, b);
    assert(result.has_value());
    return result.value();
}

[[nodiscard]] std::int32_t fixed_mul(std::int32_t a, std::int32_t b) {
    return (Fixed::from_raw(a) * Fixed::from_raw(b)).raw();
}

// The Manhattan distance between two 16.16 points, wrapping.
[[nodiscard]] std::int32_t apart(std::int32_t ax, std::int32_t ay, std::int32_t bx, std::int32_t by) {
    return wrapping_add(wrapping_abs(wrapping_sub(ax, bx)), wrapping_abs(wrapping_sub(ay, by)));
}

[[nodiscard]] std::int32_t unit_clamp(std::int32_t value) { return std::clamp(value, 0, ONE); }

[[nodiscard]] std::int32_t map_width(const MatchState& match) { return match.setup.map_width; }

// Kinds 1 and 4: the damages, then how far apart the plan's two points are
// over its size. A size of 0 cannot be divided by: below logic version 0x85
// that faults the match, and the plan scores the most there is.
[[nodiscard]] std::int32_t placed_score(MatchState& match, const ComputerPlan& plan) {
    const std::int32_t size = word(plan, PLAN_SIZE);
    if (size <= 0) {
        if (match.settings.logic_version < ZERO_SIZE_FAULTS_BELOW) {
            match.data.random.game_state = GameState::FAULT;
        }

        return std::numeric_limits<std::int32_t>::max();
    }

    const std::int32_t far =
        unit_clamp(quotient(apart(word(plan, 9), word(plan, 10), word(plan, 11), word(plan, 12)), size));
    const std::int32_t damage = wrapping_sub(word(plan, PLAN_ENEMY_DAMAGE), word(plan, PLAN_OWN_DAMAGE));
    return wrapping_add(to_fixed(damage) / 20, wrapping_mul(far, 10));
}

// Kind 2: the damages, then how far the shot goes and its length, as
// shares of the map's width.
[[nodiscard]] std::int32_t line_score(const MatchState& match, const ComputerPlan& plan) {
    const std::int32_t width = map_width(match);
    const std::int32_t far =
        unit_clamp(quotient(wrapping_add(wrapping_abs(wrapping_sub(word(plan, LINE_HIT_Y), word(plan, LINE_AT_Y))),
                                         wrapping_abs(wrapping_sub(word(plan, LINE_HIT_X), word(plan, LINE_AT_X)))),
                            width));
    const std::int32_t length = unit_clamp(quotient(word(plan, LINE_LENGTH), width));
    const std::int32_t damage = wrapping_sub(word(plan, PLAN_ENEMY_DAMAGE), word(plan, PLAN_OWN_DAMAGE));
    const std::int32_t weighed = to_fixed(damage) / 20;
    return wrapping_add(wrapping_add(wrapping_mul(far, -20), wrapping_mul(length, -20)), wrapping_mul(weighed, 5));
}

// Kind 3: the damages, then how far it lands from where it was aimed, how
// far it flies, how far its arc strays and how long it flies; the less able
// the computer, the more the last two count.
[[nodiscard]] std::int32_t thrown_score(const MatchState& match, const ComputerBlock& block, const ComputerPlan& plan) {
    const std::int32_t width = map_width(match);
    const std::int32_t missed = unit_clamp(quotient(
        apart(word(plan, THROW_HIT_X), word(plan, THROW_HIT_Y), word(plan, THROW_AT_X), word(plan, THROW_AT_Y)),
        width));
    const std::int32_t flown = unit_clamp(quotient(
        apart(word(plan, THROW_FROM_X), word(plan, THROW_FROM_Y), word(plan, THROW_HIT_X), word(plan, THROW_HIT_Y)),
        width));
    const std::int32_t unskilled = wrapping_sub(100, block.skill);
    const std::int32_t drift_weight = (wrapping_mul(unskilled, 15) / 100) + 10;
    const std::int32_t time_weight = (wrapping_mul(unskilled, 30) / 100) + 10;
    std::int32_t sum = wrapping_add(wrapping_mul(missed, -1000), wrapping_mul(flown, -1000));
    sum = wrapping_sub(sum, wrapping_mul(drift_weight, word(plan, THROW_DRIFT)));
    const std::int32_t time =
        wrapping_mul(time_weight, wrapping_mul(word(plan, THROW_FLOWN), -ONE) / FLIGHT_FRAMES_WEIGHT);
    const std::int32_t damage = wrapping_sub(word(plan, PLAN_ENEMY_DAMAGE), word(plan, PLAN_OWN_DAMAGE));
    return wrapping_add(wrapping_mul(to_fixed(damage) / 100, 230), wrapping_add(sum, time));
}

// A thrown plan's weighing: less the longer it flies, the farther it goes
// over the map's width and the more its arc strays, but never below 0x1999.
[[nodiscard]] std::int32_t thrown_weight(const ComputerPlan& plan, std::int32_t width) {
    const std::int32_t far = quotient(
        apart(word(plan, THROW_FROM_Y), word(plan, THROW_FROM_X), word(plan, THROW_HIT_Y), word(plan, THROW_HIT_X)),
        width);
    const std::int32_t time = wrapping_mul(word(plan, THROW_FLOWN), -ONE) / FLIGHT_FRAMES_WEIGHT;
    return std::clamp(wrapping_add(wrapping_sub(wrapping_sub(time, far), word(plan, THROW_DRIFT) / 2), ONE),
                      LEAST_THROW_WEIGHT, ONE);
}

}  // namespace

Launch quantize_launch(const MatchState& match, const WeaponDef& weapon, std::int32_t x, std::int32_t y,
                       std::int32_t speed_x, std::int32_t speed_y) {
    Fixed along_x = Fixed::from_raw(speed_x);
    Fixed along_y = Fixed::from_raw(speed_y);
    const std::int32_t length = math::normalize(along_x, along_y, match.settings.logic_version).raw();
    const std::optional<std::int32_t> power_steps = math::fixed_divide(length / LAUNCH_SCALE, POWER_STEP);
    assert(power_steps.has_value());
    const std::int32_t power = fixed_mul(to_fixed(power_steps.value() >> 16), POWER_STEP);

    const std::int32_t direction =
        math::atan2(Fixed::from_raw(speed_x), Fixed::from_raw(math::wrapping_neg(speed_y))).units;
    std::int32_t facing = 1;
    std::int32_t angle = 0;
    if (direction < 0x8000) {
        angle = (0x8000 - direction) * 2;
    } else {
        facing = -1;
        angle = (direction * 2) - ONE;
    }

    // Down to the aim's step.
    angle = std::clamp(to_fixed((angle * ANGLE_STEPS) >> 16) / ANGLE_STEPS, 0, ONE);
    const std::int32_t turned = facing < 0 ? (2 * ONE) - angle : angle;
    const math::Angle half{static_cast<std::uint16_t>(turned / 2)};
    const std::int32_t sine = math::sine(half).raw();
    const std::int32_t cosine = math::cosine(half).raw();

    Launch launch{.x = x, .y = y, .speed_x = 0, .speed_y = 0, .power = power, .angle = angle, .facing = facing};
    switch (aimed_type(weapon)) {
    case AimedType::BAZOOKA:
    case AimedType::HOMING_PIGEON:
    case AimedType::MORTAR:
    case AimedType::HOMING_MISSILE:
        launch.x = wrapping_add(x, wrapping_mul(sine, LAUNCH_OFFSET));
        launch.y = wrapping_add(y, wrapping_mul(cosine, LAUNCH_OFFSET));
        break;
    default:
        break;
    }

    launch.speed_x = wrapping_mul(fixed_mul(sine, power), LAUNCH_SCALE);
    launch.speed_y = wrapping_mul(fixed_mul(cosine, power), LAUNCH_SCALE);
    return launch;
}

PlanDamage weighed_damage(const MatchState& match, const ComputerPlan& plan) {
    PlanDamage damage{.enemy = word(plan, PLAN_ENEMY_DAMAGE), .own = word(plan, PLAN_OWN_DAMAGE)};
    const std::int32_t width = map_width(match);
    std::int32_t weight = 0;

    switch (kind_of(plan)) {
    case PlanKind::LINE:
        weight = unit_clamp(wrapping_sub(ONE, quotient(apart(word(plan, LINE_FROM_Y), word(plan, LINE_FROM_X),
                                                             word(plan, LINE_HIT_Y), word(plan, LINE_HIT_X)),
                                                       width)));
        break;
    case PlanKind::THROWN:
        weight = thrown_weight(plan, width);
        break;
    case PlanKind::TARGETED:
        weight = unit_clamp(
            wrapping_sub(ONE, quotient(apart(word(plan, 10), word(plan, 9), word(plan, 14), word(plan, 13)), width)));
        break;
    default:
        return damage;
    }

    damage.enemy = fixed_mul(damage.enemy, weight);
    return damage;
}

bool plan_at_least_as_good(MatchState& match, const ComputerBlock& block, const ComputerPlan& a,
                           const ComputerPlan& b) {
    if (kind_of(b) == PlanKind::NONE) {
        return false;
    }

    const bool a_hurts_own = word(a, PLAN_OWN_DAMAGE) != 0;
    const bool b_hurts_own = word(b, PLAN_OWN_DAMAGE) != 0;
    if (a_hurts_own != b_hurts_own) {
        return a_hurts_own;
    }

    const bool a_hurts_enemy = word(a, PLAN_ENEMY_DAMAGE) != 0;
    const bool b_hurts_enemy = word(b, PLAN_ENEMY_DAMAGE) != 0;
    if (a_hurts_enemy != b_hurts_enemy) {
        return b_hurts_enemy;
    }

    if (kind_of(a) == kind_of(b)) {
        switch (kind_of(a)) {
        case PlanKind::PLACED:
        case PlanKind::TARGETED: {
            const std::int32_t score_a = placed_score(match, a);
            return placed_score(match, b) >= score_a;
        }
        case PlanKind::LINE:
            return line_score(match, b) >= line_score(match, a);
        case PlanKind::THROWN:
            return thrown_score(match, block, b) >= thrown_score(match, block, a);
        case PlanKind::CLOSE:
            return wrapping_sub(word(b, PLAN_ENEMY_DAMAGE), word(b, PLAN_OWN_DAMAGE)) >=
                   wrapping_sub(word(a, PLAN_ENEMY_DAMAGE), word(a, PLAN_OWN_DAMAGE));
        default:
            break;
        }
    }

    // Different kinds: the ratios of enemy to own damage, weighed, b's
    // first; b wins unless it falls below five sixths of a's.
    const PlanDamage weighed_b = weighed_damage(match, b);
    const PlanDamage weighed_a = weighed_damage(match, a);
    const auto ratio = [](const PlanDamage& damage) {
        return quotient(to_fixed(wrapping_add(damage.enemy, RATIO_BIAS)), wrapping_add(damage.own, RATIO_BIAS));
    };
    const std::int32_t of_a = ratio(weighed_a);
    const std::int32_t of_b = ratio(weighed_b);
    return of_b >= wrapping_mul(of_a, 5) / 6;
}

}  // namespace wh::sim
