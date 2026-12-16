// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for a throw. For each enemy worm it tries every few
// of the spots the path search found, starting at a random one. It stands
// its worm at the spot, plans a throw for each fuse or flight time it may
// use, and puts the worm back. It pauses before every other spot.
#include <computer/computer.hh>
#include <computer/plans.hh>
#include <computer/shot_search.hh>
#include <computer/thinking.hh>
#include <computer/throws.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>
#include <weapons/traits.hh>
#include <weapons/weapon_settings.hh>
#include <world/collision.hh>

#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/match_setup.hh>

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

constexpr std::int32_t PIXEL = 0x10000;

// The times tried: a fused weapon's fuses, 1 to 5 seconds a second apart;
// a weapon that explodes on what it hits, 0.1 to 3 seconds 0.4 apart.
constexpr std::int32_t SHORTEST_FUSE = 0x10000;
constexpr std::int32_t LONGEST_FUSE = 0x50000;
constexpr std::int32_t FUSE_STEP = 0x10000;
constexpr std::int32_t SHORTEST_FLIGHT = 0x1999;
constexpr std::int32_t LONGEST_FLIGHT = 0x30000;
constexpr std::int32_t FLIGHT_STEP = 0x6666;
constexpr std::int32_t MILLISECONDS = 1000;
constexpr std::int32_t FRAMES_A_SECOND = 50;

// A fused throw must land within 0.3 seconds of its fuse running out; a
// throw lands within 32 pixels of where it was aimed, unless the weapon
// lets it miss.
constexpr std::int32_t FUSE_SLACK = 0x4CCC;
constexpr std::int32_t MOST_MISS = 0x200000;

// It aims 8 pixels below an enemy, or 40 above for a weapon whose shot
// breaks into more; the blast's radius is twice its size and 16 more,
// doubled for one that breaks, whose damage adds its pieces'.
constexpr std::int32_t AIM_BELOW = 8 * PIXEL;
constexpr std::int32_t AIM_ABOVE = -40 * PIXEL;
constexpr std::int32_t RADIUS_PER_SIZE = 2;
constexpr std::int32_t RADIUS_BASE = 16;
constexpr std::int32_t PERCENT = 100;

// A fire's throw may not land below where it was aimed by more than this,
// nor above the spot further than it is to the side.
constexpr std::int32_t FIRE_DROP = 8;

// About a tenth of the spots are tried for each enemy.
constexpr std::int32_t SPOT_SHARE = 10;
constexpr std::uint32_t DRAW_SHIFT = 16;

// The frame's steps.
constexpr std::int32_t NEXT_TARGET = 1;
constexpr std::int32_t NEXT_SPOT = 2;
constexpr std::int32_t TRY_SPOT = 3;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16U);
}

[[nodiscard]] std::int32_t quotient(std::int32_t a, std::int32_t b) {
    const std::optional<std::int32_t> result = math::divide(a, b);
    assert(result.has_value());
    return result.value();
}

[[nodiscard]] std::int32_t fixed_mul(std::int32_t a, std::int32_t b) {
    return (Fixed::from_raw(a) * Fixed::from_raw(b)).raw();
}

[[nodiscard]] bool breaks_up(Fragments fragments) {
    return fragments == Fragments::SECOND_SHOTS || fragments == Fragments::UNKNOWN_3;
}

}  // namespace

bool throw_kept(const ThrowSearchFrame& frame, const WeaponDef& weapon, const ComputerPlan& plan, std::int32_t time,
                std::int32_t spot_x, std::int32_t spot_y) {
    if (frame.fused != 0 &&
        wrapping_abs(wrapping_sub(quotient(to_fixed(plan[THROW_FLOWN]), FRAMES_A_SECOND), time)) > FUSE_SLACK) {
        return false;
    }

    const std::int32_t miss = wrapping_add(wrapping_abs(wrapping_sub(plan[THROW_HIT_Y], plan[THROW_AT_Y])),
                                           wrapping_abs(wrapping_sub(plan[THROW_HIT_X], plan[THROW_AT_X])));
    if (miss > MOST_MISS && weapon.computer_may_miss == 0) {
        return false;
    }

    if (frame.fire != 0) {
        const std::int32_t end_y = plan[THROW_HIT_Y] >> 16;
        if (end_y < spot_y && wrapping_abs((plan[THROW_HIT_X] >> 16) - spot_x) < wrapping_abs(end_y - spot_y)) {
            return false;
        }

        if (end_y > (plan[THROW_AT_Y] >> 16) + FIRE_DROP) {
            return false;
        }
    }

    return true;
}

namespace {

// The spot tried: the worm stood there, if it fits, and a throw planned for
// each time; the best kept, with the spot. Then the worm goes back where it
// was, if it fits there among the landscape alone.
void try_spot(ThrowSearchFrame& frame, Computer& computer, MatchState& match) {
    ComputerBlock& block = computer.block;
    const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(frame.spot));
    const std::int32_t spot_x = spot.x;
    const std::int32_t spot_y = spot.y;
    EntityBlock& worm = match.objects.get<Worm>(frame.worm).entity.block;
    const Fixed saved_x = worm.x;
    const Fixed saved_y = worm.y;
    if (!move_to(match, frame.worm, Fixed::from_raw(to_fixed(spot_x)), Fixed::from_raw(to_fixed(spot_y)))) {
        return;
    }

    const WeaponDef& weapon = weapon_def(match.setup, weapon_kind(frame.weapon));
    ComputerPlan& best = plan_into(computer, frame.into);
    std::int32_t frames = wrapping_mul(frame.first_time, FRAMES_A_SECOND);
    for (std::int32_t time = frame.first_time; time <= frame.last_time; time = wrapping_add(time, frame.time_step),
                      frames = wrapping_add(frames, wrapping_mul(frame.time_step, FRAMES_A_SECOND))) {
        const ThrowAim aim{.from_x = to_fixed(spot_x),
                           .from_y = to_fixed(spot_y),
                           .at_x = frame.target_x,
                           .at_y = frame.target_y,
                           .pull_x = frame.pull_x,
                           .pull_y = frame.pull_y,
                           .frames = frames >> 16,
                           .radius = frame.radius,
                           .damage = frame.damage,
                           .lands_anywhere = frame.fused != 0};
        const std::optional<ComputerPlan> plan =
            plan_throw(match, block, frame.worm, computer.run.picture, weapon_kind(frame.weapon), aim);
        if (!plan.has_value() || !throw_kept(frame, weapon, plan.value(), time, spot_x, spot_y)) {
            continue;
        }

        if (frame.found == 0 || !plan_at_least_as_good(match, block, plan.value(), best)) {
            best = plan.value();
            best[THROW_SPOT] = frame.spot;
        }

        ++frame.found;
    }

    // Back where it stood, if the landscape alone leaves room for it there;
    // otherwise it stays at the spot.
    const std::uint32_t layers = worm.collides_with;
    worm.collides_with = layer_bit(Layer::LANDSCAPE);
    static_cast<void>(move_to(match, frame.worm, saved_x, saved_y));
    worm.collides_with = layers;
}

}  // namespace

ThrowSearchFrame throw_search(const MatchState& match, Computer& computer, Weapon weapon, PlanInto into) {
    const WeaponDef& definition = weapon_def(match.setup, weapon);
    plan_into(computer, into)[PLAN_KIND] = 0;
    ThrowSearchFrame frame{.weapon = static_cast<std::int32_t>(std::to_underlying(weapon)), .into = into};
    const ShotConfig& shot = weapon_settings<LaunchSettings>(definition).shots.first_shot;
    if (weapon_traits(definition).shows_fuse != 0) {
        frame.first_time = SHORTEST_FUSE;
        frame.last_time = LONGEST_FUSE;
        frame.time_step = FUSE_STEP;
        frame.fused = 1;
    } else if ((shot.hits & layer_bit(Layer::LANDSCAPE)) != 0) {
        frame.first_time = SHORTEST_FLIGHT;
        frame.last_time = LONGEST_FLIGHT;
        frame.time_step = FLIGHT_STEP;
    } else {
        frame.first_time = quotient(to_fixed(shot.fuse_ms), MILLISECONDS);
        frame.last_time = frame.first_time;
        frame.time_step = FUSE_STEP;
        frame.fused = 1;
    }

    return frame;
}

// The search. Nothing without spots or without the weapon. It gives
// whether any throw made a plan.
Flowed step(ThrowSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    for (;;) {
        switch (frame.at) {
        case 0: {
            if (block.spot_count == 0 ||
                available_ammo(match, static_cast<std::uint32_t>(block.team), weapon_kind(frame.weapon)) == 0) {
                return give(0);
            }

            const LaunchSettings settings =
                weapon_settings<LaunchSettings>(weapon_def(match.setup, weapon_kind(frame.weapon)));
            const ShotConfig& shot = settings.shots.first_shot;
            const auto fragments = static_cast<Fragments>(settings.shots.fragments[fragment::KIND]);
            frame.damage = shot.explosion_size;
            frame.radius = wrapping_add(wrapping_mul(shot.explosion_size, RADIUS_PER_SIZE), RADIUS_BASE);
            frame.lift = AIM_BELOW;
            if (breaks_up(fragments)) {
                frame.damage = wrapping_add(frame.damage, wrapping_mul(settings.shots.second_shot.explosion_size,
                                                                       settings.shots.fragments[fragment::COUNT]));
                frame.radius = wrapping_mul(frame.radius, RADIUS_PER_SIZE);
                frame.lift = AIM_ABOVE;
            }

            frame.fire = fragments == Fragments::FIRE ? 1 : 0;
            frame.pull_x = fixed_mul(quotient(to_fixed(shot.wind_percent), PERCENT), match.world.water.wind);
            frame.pull_y = fixed_mul(quotient(to_fixed(shot.gravity_percent), PERCENT), match.world.water.gravity);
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
            frame.target_y = wrapping_add(at.y.raw(), frame.lift);
            frame.step = std::max(block.spot_count / SPOT_SHARE, 1);
            frame.spot = static_cast<std::int32_t>((step_computer_random(block) >> DRAW_SHIFT) %
                                                   static_cast<std::uint32_t>(frame.step));
            frame.at = NEXT_SPOT;
            break;
        }
        case NEXT_SPOT:
            if (frame.spot >= block.spot_count) {
                frame.at = NEXT_TARGET;
                break;
            }

            ++frame.ticks;
            frame.at = TRY_SPOT;
            if ((frame.ticks & 1) != 0) {
                return pause();
            }

            break;
        default:
            try_spot(frame, computer, match);
            frame.spot += frame.step;
            frame.at = NEXT_SPOT;
            break;
        }
    }
}

}  // namespace wh::sim
