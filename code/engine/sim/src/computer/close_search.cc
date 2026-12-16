// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for a close-combat blow. WA.exe plans only the Fire
// Punch. For each enemy worm it pauses, then tries every spot the path
// search found, facing each way: the blow reaches a box beside the worm,
// as high as the punch carries it, and every worm in that box counts.
// Which enemy it pauses for does not change the blows, so each is tried
// once for every enemy.
#include <computer/computer.hh>
#include <computer/plans.hh>
#include <computer/shot_search.hh>
#include <computer/thinking.hh>
#include <computer/throws.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>
#include <weapons/weapon_settings.hh>
#include <world/collision.hh>

#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/match_setup.hh>

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_sub;

// The punch's rise, in hundredths of 6 pixels a frame.
constexpr std::int32_t RISE_UNIT = 0x60000;
constexpr std::int32_t PERCENT = 100;

// The box: 20 pixels to the side the worm faces, from 15 pixels above the
// height the punch rises to, down to 15 below the worm.
constexpr std::int32_t REACH = 20;
constexpr std::int32_t HEAD_ROOM = 15;
constexpr std::int32_t BOTTOM = 15;

// The frame's steps.
constexpr std::int32_t NEXT_TARGET = 1;
constexpr std::int32_t TRY_SPOTS = 2;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16U);
}

[[nodiscard]] std::int32_t quotient(std::int32_t a, std::int32_t b) {
    const std::optional<std::int32_t> result = math::divide(a, b);
    assert(result.has_value());
    return result.value();
}

}  // namespace

ComputerPlan close_plan(const MatchState& match, const ComputerBlock& block, ObjectId worm, Weapon weapon,
                        std::int32_t x, std::int32_t y, std::int32_t top, std::int32_t damage, std::int32_t facing) {
    const PushBox box =
        facing < 0 ? PushBox{.left = -REACH, .top = top, .right = 0} : PushBox{.left = 0, .top = top, .right = REACH};
    ComputerPlan plan{};
    plan[PLAN_WEAPON] = static_cast<std::int32_t>(std::to_underlying(weapon));
    plan[PLAN_WEAPON_DEF] = plan[PLAN_WEAPON];
    plan[PLAN_KIND] = static_cast<std::int32_t>(PlanKind::CLOSE);
    plan[CLOSE_LEFT] = box.left;
    plan[CLOSE_TOP] = box.top;
    plan[CLOSE_RIGHT] = box.right;
    plan[CLOSE_BOTTOM] = BOTTOM;
    plan[CLOSE_X] = x;
    plan[CLOSE_Y] = y;
    plan[CLOSE_FACING] = facing;
    plan[CLOSE_SPOT] = -1;
    const PlanDamage hurt = push_damage(match, block, worm, x, y, box, damage, facing);
    plan[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    plan[PLAN_OWN_DAMAGE] = hurt.own;
    return plan;
}

CloseSearchFrame close_search(Computer& computer, Weapon weapon, PlanInto into) {
    plan_into(computer, into)[PLAN_KIND] = 0;
    return CloseSearchFrame{.weapon = static_cast<std::int32_t>(std::to_underlying(weapon)), .into = into};
}

namespace {

// Each spot in turn: the worm stood there, if it fits, and a blow planned
// facing left, then right; a blow that hurts an enemy is kept if it is the
// best, with the spot. Then the worm goes back where it was, if it fits
// there among the landscape alone.
void try_spots(CloseSearchFrame& frame, Computer& computer, MatchState& match) {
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

        for (const std::int32_t facing : {-1, 1}) {
            const ComputerPlan plan = close_plan(match, block, frame.worm, weapon, to_fixed(spot.x), to_fixed(spot.y),
                                                 frame.top, frame.damage, facing);
            if (plan[PLAN_ENEMY_DAMAGE] == 0) {
                continue;
            }

            if (frame.found == 0 || !plan_at_least_as_good(match, block, plan, best)) {
                best = plan;
                best[CLOSE_SPOT] = index;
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

// The search. Nothing without spots, for any weapon but the Fire Punch, or
// without it. It gives whether any blow would hurt an enemy.
Flowed step(CloseSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    for (;;) {
        switch (frame.at) {
        case 0: {
            const Weapon weapon = weapon_kind(frame.weapon);
            if (block.spot_count == 0 || weapon != Weapon::FIRE_PUNCH) {
                return give(0);
            }

            // How high the punch rises: its speed up, less the gravity each
            // frame, added up while it still rises.
            const FirePunchSettings punch = weapon_settings<FirePunchSettings>(weapon_def(match.setup, weapon));
            const std::int32_t gravity = match.world.water.gravity;
            std::int32_t speed = quotient(wrapping_mul(punch.rise, RISE_UNIT), PERCENT);
            if (speed > 0 && gravity <= 0) {
                match.unported.note("a computer player's Fire Punch with no gravity, which WA.exe never ends");
                return give(0);
            }

            std::int32_t rise = 0;
            while (speed > 0) {
                rise = wrapping_add(rise, speed);
                speed = wrapping_sub(speed, gravity);
            }

            frame.damage = punch.damage;
            frame.top = -HEAD_ROOM - (rise >> 16);
            if (available_ammo(match, static_cast<std::uint32_t>(block.team), weapon) == 0) {
                return give(0);
            }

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
