// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for a strike: the Air, Napalm and Mail Strikes, the
// MB Bomb, the Sheep Strike, the Carpet Bomb and the Concrete Donkey.
// It tries the plane's run from the left, and only if that finds anything,
// from the right too, keeping the better. In each run, for each enemy worm
// it pauses, then tries every few of the spots from a random one: it stands
// its worm there, follows the line the drops fall along down to the enemy,
// counts the blast where the line first meets the landscape, and puts the
// worm back.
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

#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/match_setup.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_sub;

// The drops' line starts 208 pixels above the map's top.
constexpr std::int32_t ABOVE = 0xD00000;

// The line is tested a pixel at a time, at 8 pixels 4 apart around each.
constexpr std::int32_t STEP = 0x10000;
constexpr std::int32_t REACH = 4;

// A drop's sideways speed is in 25ths of the strike's.
constexpr std::int32_t DROP_SPEED_DIVISOR = 25;

// The blast counted where the drops land: twice a drop's and 16 more
// across, and its damage, then both for every drop. A drop that breaks up
// doubles it across, its damage adding its pieces'.
constexpr std::int32_t SIZE_PER_STRENGTH = 2;
constexpr std::int32_t SIZE_BASE = 16;
constexpr std::int32_t PERCENT = 100;

// About a tenth of the spots are tried for each enemy.
constexpr std::int32_t SPOT_SHARE = 10;
constexpr std::uint32_t DRAW_SHIFT = 16;

// The Concrete Donkey is not called in from a spot within 256 pixels across
// of the enemy.
constexpr std::int32_t DONKEY_CLEARANCE = 256;

// The frame's steps.
constexpr std::int32_t RUN = 1;
constexpr std::int32_t NEXT_TARGET = 2;
constexpr std::int32_t TRY_SPOTS = 3;
constexpr std::int32_t RUN_DONE = 4;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16U);
}

[[nodiscard]] std::int32_t fixed_mul(std::int32_t a, std::int32_t b) {
    return (Fixed::from_raw(a) * Fixed::from_raw(b)).raw();
}

// Where the line the wind slants starts above the map: as far across from
// the enemy as the wind takes a drop on the way down.
[[nodiscard]] std::int32_t slanted_release(const StrikeAim& aim) {
    return wrapping_sub(aim.at_x, fixed_mul(wrapping_add(aim.at_y, ABOVE), aim.slope));
}

// The plan the run fills: the best's for the run from the left, its own for
// the run from the right.
[[nodiscard]] ComputerPlan& run_plan(Computer& computer, StrikeSearchFrame& frame) {
    return frame.direction < 0 ? plan_into(computer, frame.into) : frame.other;
}

}  // namespace

std::optional<ComputerPlan> strike_plan(MatchState& match, const ComputerBlock& block, ObjectId worm,
                                        const CollisionMask& picture, Weapon weapon, const StrikeAim& aim) {
    const AirStrikeWeapon strike = strike_settings(weapon_def(match.setup, weapon));
    const bool windless = drop_shots(strike).first_shot.wind_percent == 0;

    // Without the wind, the plane starts its row of drops half its length
    // early, and earlier by as far as a drop carries on in its fall to the
    // enemy's height.
    std::int32_t release = 0;
    if (windless) {
        const std::int32_t gravity = match.world.water.gravity;
        std::int32_t carried = 0;
        if (aim.at_y > -ABOVE) {
            if (gravity == 0) {
                match.unported.note("a computer player's strike with no gravity, which WA.exe never ends");
                return std::nullopt;
            }

            const std::int32_t drift = to_fixed(wrapping_mul(strike.drop_speed, aim.direction)) / DROP_SPEED_DIVISOR;
            std::int32_t fall = -ABOVE;
            std::int32_t speed = 0;
            do {
                speed = wrapping_add(speed, gravity);
                carried = wrapping_add(carried, drift);
                fall = wrapping_add(fall, speed);
            } while (fall < aim.at_y);
        }

        const std::int32_t row = to_fixed(wrapping_mul(wrapping_mul(strike.spacing, strike.drops), aim.direction)) / 2;
        release = wrapping_sub(wrapping_sub(aim.at_x, row), carried);
    } else {
        release = slanted_release(aim);
    }

    Fixed along_x = Fixed::from_raw(wrapping_sub(aim.at_x, release));
    Fixed along_y = Fixed::from_raw(wrapping_add(aim.at_y, ABOVE));
    static_cast<void>(math::normalize(along_x, along_y, match.settings.logic_version));
    // A line that does not go down stays above the map, where nothing is
    // solid: WA.exe follows it for ever.
    if (along_y.raw() == 0) {
        match.unported.note("a computer player's strike along a level line, which WA.exe never ends");
        return std::nullopt;
    }

    const std::int32_t water = match.data.frame.water_level;
    std::int32_t gone = 0;
    std::int32_t pixel_x = release >> 16;
    std::int32_t pixel_y = wrapping_sub(0, ABOVE) >> 16;
    for (;;) {
        if (pixel_y > water) {
            return std::nullopt;
        }

        if (picture_solid_around(picture, pixel_x, pixel_y, REACH)) {
            break;
        }

        gone = wrapping_add(gone, STEP);
        pixel_x = wrapping_add(fixed_mul(along_x.raw(), gone), release) >> 16;
        pixel_y = wrapping_sub(fixed_mul(along_y.raw(), gone), ABOVE) >> 16;
    }

    // WA.exe keeps the line the wind slants as the plane's start, with the
    // wind or without.
    ComputerPlan plan{};
    plan[PLAN_WEAPON] = static_cast<std::int32_t>(std::to_underlying(weapon));
    plan[PLAN_WEAPON_DEF] = plan[PLAN_WEAPON];
    plan[PLAN_KIND] = static_cast<std::int32_t>(PlanKind::TARGETED);
    plan[PLAN_SIZE] = aim.size;
    plan[TARGETED_DAMAGE] = aim.damage;
    plan[TARGETED_FROM_X] = aim.from_x;
    plan[TARGETED_FROM_Y] = aim.from_y;
    plan[TARGETED_AT_X] = aim.at_x;
    plan[TARGETED_AT_Y] = aim.at_y;
    plan[TARGETED_HIT_X] = to_fixed(pixel_x);
    plan[TARGETED_HIT_Y] = to_fixed(pixel_y);
    plan[TARGETED_RELEASE_X] = windless ? slanted_release(aim) : release;
    plan[TARGETED_AIM_Y] = aim.at_y;
    plan[TARGETED_DIRECTION] = aim.direction;
    plan[TARGETED_SPOT] = -1;
    const PlanDamage hurt =
        blast_damage(match, block, worm, false, plan[TARGETED_HIT_X], plan[TARGETED_HIT_Y], aim.size, aim.damage);
    plan[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    plan[PLAN_OWN_DAMAGE] = hurt.own;
    return plan;
}

StrikeSearchFrame strike_search(Computer& computer, Weapon weapon, PlanInto into) {
    plan_into(computer, into)[PLAN_KIND] = 0;
    return StrikeSearchFrame{.weapon = static_cast<std::int32_t>(std::to_underlying(weapon)), .into = into};
}

namespace {

// The run's start: nothing without spots or the weapon; else the blast and
// the wind's slant from the weapon.
[[nodiscard]] bool start_run(StrikeSearchFrame& frame, Computer& computer, const MatchState& match) {
    const ComputerBlock& block = computer.block;
    const Weapon weapon = weapon_kind(frame.weapon);
    run_plan(computer, frame)[PLAN_KIND] = 0;
    frame.found = 0;
    if (block.spot_count == 0 || available_ammo(match, static_cast<std::uint32_t>(block.team), weapon) == 0) {
        return false;
    }

    const AirStrikeWeapon strike = strike_settings(weapon_def(match.setup, weapon));
    const ShotSet drop = drop_shots(strike);
    std::int32_t damage = drop.first_shot.explosion_size;
    std::int32_t size = wrapping_add(wrapping_mul(damage, SIZE_PER_STRENGTH), SIZE_BASE);
    const auto fragments = static_cast<Fragments>(drop.fragments[fragment::KIND]);
    if (fragments == Fragments::SECOND_SHOTS || fragments == Fragments::UNKNOWN_3) {
        damage = wrapping_add(damage, wrapping_mul(drop.second_shot.explosion_size, drop.fragments[fragment::COUNT]));
        size = wrapping_mul(size, SIZE_PER_STRENGTH);
    }

    frame.size = wrapping_mul(strike.drops, size);
    frame.damage = wrapping_mul(strike.drops, damage);
    // WA.exe weighs the wind by the percentage a strike keeps in the word
    // other weapons keep their type in (the Napalm Strike's 70), not by its
    // drops' own share of the wind.
    frame.slope = wrapping_mul(match.world.water.wind, strike.type) / PERCENT;
    frame.target = -1;
    return true;
}

// Every few spots for the enemy: the worm stood there, if it fits, and the
// strike planned; the best kept, with the spot. Then the worm goes back
// where it was, if it fits there among the landscape alone.
void try_spots(StrikeSearchFrame& frame, Computer& computer, MatchState& match) {
    const ComputerBlock& block = computer.block;
    ComputerPlan& best = run_plan(computer, frame);
    EntityBlock& worm = match.objects.get<Worm>(frame.worm).entity.block;
    const Weapon weapon = weapon_kind(frame.weapon);
    const std::int32_t step = std::max(block.spot_count / SPOT_SHARE, 1);

    for (std::int32_t index = frame.first; index < block.spot_count; index += step) {
        const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(index));
        if (weapon == Weapon::DONKEY && wrapping_abs(spot.x - (frame.target_x >> 16)) < DONKEY_CLEARANCE) {
            continue;
        }

        const Fixed saved_x = worm.x;
        const Fixed saved_y = worm.y;
        if (!move_to(match, frame.worm, Fixed::from_int(spot.x), Fixed::from_int(spot.y))) {
            continue;
        }

        const StrikeAim aim{.from_x = to_fixed(spot.x),
                            .from_y = to_fixed(spot.y),
                            .at_x = frame.target_x,
                            .at_y = frame.target_y,
                            .slope = frame.slope,
                            .size = frame.size,
                            .damage = frame.damage,
                            .direction = frame.direction};
        const std::optional<ComputerPlan> plan =
            strike_plan(match, block, frame.worm, computer.run.picture, weapon, aim);
        if (plan.has_value()) {
            if (frame.found == 0 || !plan_at_least_as_good(match, block, plan.value(), best)) {
                best = plan.value();
                best[TARGETED_SPOT] = index;
            }

            ++frame.found;
        }

        const std::uint32_t layers = worm.collides_with;
        worm.collides_with = layer_bit(Layer::LANDSCAPE);
        static_cast<void>(move_to(match, frame.worm, saved_x, saved_y));
        worm.collides_with = layers;
    }
}

}  // namespace

// The search. The run from the right is tried only when the run from the
// left found a plan, and replaces it only when better. It gives whether
// the run from the left found any.
Flowed step(StrikeSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    for (;;) {
        switch (frame.at) {
        case 0:
            frame.worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
            frame.direction = -1;
            frame.at = RUN;
            break;
        case RUN:
            frame.at = start_run(frame, computer, match) ? NEXT_TARGET : RUN_DONE;
            break;
        case NEXT_TARGET: {
            const std::int32_t from = frame.target + 1;
            frame.target = next_enemy(match, block.team, static_cast<std::size_t>(from));
            if (frame.target < 0) {
                frame.at = RUN_DONE;
                break;
            }

            const ObjectId enemy = match.world.entities[static_cast<std::size_t>(frame.target)];
            const EntityBlock& at = match.objects.get<Worm>(enemy).entity.block;
            frame.target_x = at.x.raw();
            frame.target_y = at.y.raw();
            const std::int32_t step = std::max(block.spot_count / SPOT_SHARE, 1);
            frame.first = static_cast<std::int32_t>((step_computer_random(block) >> DRAW_SHIFT) %
                                                    static_cast<std::uint32_t>(step));
            frame.at = TRY_SPOTS;
            return pause();
        }
        case TRY_SPOTS:
            try_spots(frame, computer, match);
            frame.at = NEXT_TARGET;
            break;
        default:
            if (frame.direction < 0) {
                if (frame.found == 0) {
                    return give(0);
                }

                frame.direction = 1;
                frame.at = RUN;
                break;
            }

            if (frame.found != 0 &&
                !plan_at_least_as_good(match, block, frame.other, plan_into(computer, frame.into))) {
                plan_into(computer, frame.into) = frame.other;
            }

            return give(1);
        }
    }
}

}  // namespace wh::sim
