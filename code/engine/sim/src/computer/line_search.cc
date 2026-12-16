// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for a gun's shot. For each enemy worm it pauses,
// then tries every spot the path search found: it stands its worm there,
// follows a straight shot along the aim the worm can set until it stops,
// counts the blast where it stops, and puts the worm back.
#include <computer/computer.hh>
#include <computer/plans.hh>
#include <computer/shot_picture.hh>
#include <computer/shot_search.hh>
#include <computer/thinking.hh>
#include <computer/throws.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>
#include <weapons/weapon_settings.hh>
#include <world/collision.hh>

#include <wh/math/angle.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/match_setup.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_neg;
using math::wrapping_sub;

constexpr std::int32_t PIXEL = 0x10000;
constexpr std::int32_t ONE = 0x10000;

// The aim's angle in the worm's steps: 128 to a half turn.
constexpr std::int32_t ANGLE_STEPS = 128;
constexpr std::int32_t LEVEL = 0x8000;

// The shot stops where the picture is solid this many pixels from it, and
// may go as far past the map's edges.
constexpr std::int32_t REACH = 3;

// The blast counted where the shot stops: twice the gun's damage and 8
// more across; its damage, each pellet's. It aims 4 pixels below an enemy.
constexpr std::int32_t RADIUS_PER_DAMAGE = 2;
constexpr std::int32_t RADIUS_BASE = 8;
constexpr std::int32_t AIM_BELOW = 4 * PIXEL;

// The frame's steps.
constexpr std::int32_t NEXT_TARGET = 1;
constexpr std::int32_t TRY_SPOTS = 2;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16U);
}

[[nodiscard]] std::int32_t fixed_mul(std::int32_t a, std::int32_t b) {
    return (Fixed::from_raw(a) * Fixed::from_raw(b)).raw();
}

// Whether the picture is solid around (x, y). WA.exe tests the point 3
// pixels left twice and the one 3 pixels right never.
[[nodiscard]] bool solid_near(const CollisionMask& picture, std::int32_t x, std::int32_t y) {
    struct Offset {
        std::int32_t x;
        std::int32_t y;
    };

    static constexpr std::array<Offset, 8> AROUND{{{-REACH, -REACH},
                                                   {0, -REACH},
                                                   {REACH, -REACH},
                                                   {-REACH, 0},
                                                   {0, 0},
                                                   {-REACH, REACH},
                                                   {0, REACH},
                                                   {REACH, REACH}}};
    return std::ranges::any_of(AROUND, [&](Offset at) { return picture_solid(picture, x + at.x, y + at.y); });
}

// Whether a pixel is within the map and the distance past its edges a shot
// may go: a test of the distance from the far side, unsigned.
[[nodiscard]] bool within(std::int32_t at, std::int32_t size) {
    return static_cast<std::uint32_t>(at + REACH) < static_cast<std::uint32_t>(size + (2 * REACH));
}

}  // namespace

LineAim aim_along(const MatchState& match, Fixed& x, Fixed& y) {
    static_cast<void>(math::normalize(x, y, match.settings.logic_version));
    const std::int32_t direction = math::atan2(x, Fixed::from_raw(wrapping_neg(y.raw()))).units;
    LineAim aim{.angle = 0, .facing = 1};
    if (direction < LEVEL) {
        aim.angle = (LEVEL - direction) * 2;
    } else {
        aim.facing = -1;
        aim.angle = (direction * 2) - ONE;
    }

    // Down to the aim's step.
    aim.angle = std::clamp(to_fixed((aim.angle * ANGLE_STEPS) >> 16) / ANGLE_STEPS, 0, ONE);
    const std::int32_t turned = aim.facing < 0 ? (2 * ONE) - aim.angle : aim.angle;
    const math::Angle half{static_cast<std::uint16_t>(turned / 2)};
    x = math::sine(half);
    y = math::cosine(half);
    return aim;
}

std::optional<ComputerPlan> plan_line(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                      const CollisionMask& picture, Weapon weapon, const LineShot& shot) {
    Fixed along_x = Fixed::from_raw(wrapping_sub(shot.to_x, shot.from_x));
    Fixed along_y = Fixed::from_raw(wrapping_sub(shot.to_y, shot.from_y));
    const LineAim aim = aim_along(match, along_x, along_y);
    const std::int32_t length = math::normalize(along_x, along_y, match.settings.logic_version).raw();
    const std::int32_t reach = to_fixed(weapon_settings<GunSettings>(weapon_def(match.setup, weapon)).range);
    // WA.exe also refuses a negative range, which this has refused
    // already: the aim's vector is about 1 long.
    if (length > reach) {
        return std::nullopt;
    }

    std::int32_t gone = 0;
    std::int32_t pixel_x = 0;
    std::int32_t pixel_y = 0;
    for (;;) {
        pixel_x = wrapping_add(fixed_mul(along_x.raw(), gone), shot.from_x) >> 16;
        pixel_y = wrapping_add(fixed_mul(along_y.raw(), gone), shot.from_y) >> 16;
        if (!within(pixel_x, picture.width) || !within(pixel_y, picture.height)) {
            return std::nullopt;
        }

        if (solid_near(picture, pixel_x, pixel_y)) {
            break;
        }

        // Out of range, it is planned as stopping a pixel past its last.
        gone = wrapping_add(gone, PIXEL);
        if (gone > reach) {
            break;
        }
    }

    if (gone <= 0) {
        return std::nullopt;
    }

    ComputerPlan plan{};
    plan[PLAN_WEAPON] = static_cast<std::int32_t>(std::to_underlying(weapon));
    plan[PLAN_WEAPON_DEF] = plan[PLAN_WEAPON];
    plan[PLAN_KIND] = static_cast<std::int32_t>(PlanKind::LINE);
    plan[PLAN_SIZE] = shot.radius;
    plan[LINE_DAMAGE] = shot.damage;
    plan[LINE_LENGTH] = gone;
    plan[LINE_FROM_X] = shot.from_x;
    plan[LINE_FROM_Y] = shot.from_y;
    plan[LINE_AT_X] = shot.to_x;
    plan[LINE_AT_Y] = shot.to_y;
    plan[LINE_HIT_X] = to_fixed(pixel_x);
    plan[LINE_HIT_Y] = to_fixed(pixel_y);
    plan[LINE_ANGLE] = aim.angle;
    plan[LINE_FACING] = aim.facing;
    plan[LINE_SPOT] = -1;
    const PlanDamage hurt =
        blast_damage(match, block, worm, false, plan[LINE_HIT_X], plan[LINE_HIT_Y], shot.radius, shot.damage);
    plan[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    plan[PLAN_OWN_DAMAGE] = hurt.own;
    return plan;
}

LineSearchFrame line_search(Computer& computer, Weapon weapon, PlanInto into) {
    plan_into(computer, into)[PLAN_KIND] = 0;
    return LineSearchFrame{.weapon = static_cast<std::int32_t>(std::to_underlying(weapon)), .into = into};
}

namespace {

// Each spot in turn: the worm stood there, if it fits, and the shot at the
// enemy planned; the best kept, with the spot. Then the worm goes back
// where it was, if it fits there among the landscape alone.
void try_spots(LineSearchFrame& frame, Computer& computer, MatchState& match) {
    ComputerBlock& block = computer.block;
    ComputerPlan& best = plan_into(computer, frame.into);
    EntityBlock& worm = match.objects.get<Worm>(frame.worm).entity.block;
    const Weapon weapon = weapon_kind(frame.weapon);

    for (std::int32_t index = 0; index < block.spot_count; ++index) {
        const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(index));
        const Fixed saved_x = worm.x;
        const Fixed saved_y = worm.y;
        if (!move_to(match, frame.worm, Fixed::from_int(spot.x), Fixed::from_int(spot.y))) {
            continue;
        }

        const LineShot shot{.from_x = to_fixed(spot.x),
                            .from_y = to_fixed(spot.y),
                            .to_x = frame.target_x,
                            .to_y = frame.target_y,
                            .radius = frame.radius,
                            .damage = frame.damage};
        const std::optional<ComputerPlan> plan =
            plan_line(match, block, frame.worm, computer.run.picture, weapon, shot);
        if (plan.has_value()) {
            if (frame.found == 0 || !plan_at_least_as_good(match, block, plan.value(), best)) {
                best = plan.value();
                best[LINE_SPOT] = index;
            }

            ++frame.found;
        }

        // Back where it stood, if the landscape alone leaves room for it
        // there; otherwise it stays at the spot.
        const std::uint32_t layers = worm.collides_with;
        worm.collides_with = layer_bit(Layer::LANDSCAPE);
        static_cast<void>(move_to(match, frame.worm, saved_x, saved_y));
        worm.collides_with = layers;
    }
}

}  // namespace

// The search. Nothing without spots or without the gun. It gives whether
// any shot made a plan.
Flowed step(LineSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    for (;;) {
        switch (frame.at) {
        case 0: {
            if (block.spot_count == 0 ||
                available_ammo(match, static_cast<std::uint32_t>(block.team), weapon_kind(frame.weapon)) == 0) {
                return give(0);
            }

            const GunSettings gun = weapon_settings<GunSettings>(weapon_def(match.setup, weapon_kind(frame.weapon)));
            frame.radius = wrapping_add(wrapping_mul(gun.damage, RADIUS_PER_DAMAGE), RADIUS_BASE);
            frame.damage = wrapping_mul(gun.pellets, gun.damage);
            frame.worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
            frame.target = -1;
            frame.at = NEXT_TARGET;
            break;
        }
        case NEXT_TARGET: {
            const std::int32_t from = frame.target + 1;
            frame.target = next_enemy(match, block.team, static_cast<std::size_t>(from));
            if (frame.target < 0) {
                return give(frame.found != 0 ? 1 : 0);
            }

            const ObjectId enemy = match.world.entities[static_cast<std::size_t>(frame.target)];
            const EntityBlock& at = match.objects.get<Worm>(enemy).entity.block;
            frame.target_x = at.x.raw();
            frame.target_y = wrapping_add(at.y.raw(), AIM_BELOW);
            frame.at = TRY_SPOTS;
            return pause();
        }
        default:
            try_spots(frame, computer, match);
            frame.at = NEXT_TARGET;
            break;
        }
    }
}

}  // namespace wh::sim
