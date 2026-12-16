// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for a placed weapon: Dynamite, the Mine and the
// Ming Vase. For each enemy worm it tries every few of the spots, starting
// at a random one, for one within reach of the enemy to set it down at. For
// the best, it finds the route the worm can take from there, picks the place
// on it farthest from the blast, and counts the blast again with the worm
// standing there.
#include <computer/computer.hh>
#include <computer/places.hh>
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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_mul;
using math::wrapping_sub;

// A spot no more than 8 pixels below the enemy and within 20 of it.
constexpr std::int32_t MOST_BELOW = 0x80000;
constexpr std::int32_t MOST_APART = 0x140000;

// The blast's size is twice its strength and 16 more, doubled for a shot
// that breaks up, whose damage adds its pieces'.
constexpr std::int32_t SIZE_PER_STRENGTH = 2;
constexpr std::int32_t SIZE_BASE = 16;

// About a tenth of the spots are tried for each enemy.
constexpr std::int32_t SPOT_SHARE = 10;
constexpr std::uint32_t DRAW_SHIFT = 16;

// The frame's step after the route search.
constexpr std::int32_t ROUTED = 1;

[[nodiscard]] std::int32_t to_fixed(std::int32_t a) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) << 16U);
}

// The blast a placed weapon is counted with, by how it is placed: a mine
// set down, or a weapon dropped with its shot's explosion. Nothing for any
// other.
struct PlacedBlast {
    std::int32_t size;
    std::int32_t damage;
};

[[nodiscard]] std::optional<PlacedBlast> placed_blast(const WeaponDef& weapon) {
    const auto mode = static_cast<PlacingMode>(weapon_settings<PlacedMineSettings>(weapon).mode);
    if (mode == PlacingMode::SET_DOWN) {
        const std::int32_t strength = weapon_settings<PlacedMineSettings>(weapon).mine.strength;
        return PlacedBlast{.size = wrapping_add(wrapping_mul(strength, SIZE_PER_STRENGTH), SIZE_BASE),
                           .damage = strength};
    }

    if (mode != PlacingMode::DROPPED) {
        return std::nullopt;
    }

    const ShotSet shots = weapon_settings<LaunchSettings>(weapon).shots;
    const std::int32_t strength = shots.first_shot.explosion_size;
    PlacedBlast blast{.size = wrapping_add(wrapping_mul(strength, SIZE_PER_STRENGTH), SIZE_BASE), .damage = strength};
    const auto fragments = static_cast<Fragments>(shots.fragments[fragment::KIND]);
    if (fragments == Fragments::SECOND_SHOTS || fragments == Fragments::UNKNOWN_3) {
        blast.damage =
            wrapping_add(wrapping_mul(shots.second_shot.explosion_size, shots.fragments[fragment::COUNT]), strength);
        blast.size = wrapping_mul(blast.size, SIZE_PER_STRENGTH);
    }

    return blast;
}

// The best spot to set the weapon down at, into the plan: for each enemy,
// every few spots from a random start. Whether any was in reach.
[[nodiscard]] bool best_spot(MatchState& match, Computer& computer, const PlacedSearchFrame& frame) {
    ComputerBlock& block = computer.block;
    ComputerPlan& best = plan_into(computer, frame.into);
    const Weapon weapon = weapon_kind(frame.weapon);
    best[PLAN_KIND] = 0;
    if (block.spot_count == 0 || available_ammo(match, static_cast<std::uint32_t>(block.team), weapon) == 0) {
        return false;
    }

    const std::optional<PlacedBlast> blast = placed_blast(weapon_def(match.setup, weapon));
    if (!blast.has_value()) {
        return false;
    }

    std::int32_t found = 0;
    for (std::int32_t target = next_enemy(match, block.team, 0); target >= 0;
         target = next_enemy(match, block.team, static_cast<std::size_t>(target) + 1)) {
        const ObjectId enemy = match.world.entities[static_cast<std::size_t>(target)];
        const EntityBlock& at = match.objects.get<Worm>(enemy).entity.block;
        const std::int32_t step = std::max(block.spot_count / SPOT_SHARE, 1);
        for (auto index = static_cast<std::int32_t>((step_computer_random(block) >> DRAW_SHIFT) %
                                                    static_cast<std::uint32_t>(step));
             index < block.spot_count; index += step) {
            const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(index));
            const PlacedAim aim{.from_x = to_fixed(spot.x),
                                .from_y = to_fixed(spot.y),
                                .at_x = at.x.raw(),
                                .at_y = at.y.raw(),
                                .size = blast->size,
                                .damage = blast->damage};
            const std::optional<ComputerPlan> plan = placed_plan(match, block, frame.worm, weapon, aim);
            if (!plan.has_value()) {
                continue;
            }

            if (found == 0 || !plan_at_least_as_good(match, block, plan.value(), best)) {
                best = plan.value();
                best[PLACED_SPOT] = index;
            }

            ++found;
        }
    }

    return found != 0;
}

// The worm back where it stood, if the landscape alone leaves room for it
// there; otherwise it stays.
void put_back(MatchState& match, const PlacedSearchFrame& frame) {
    EntityBlock& worm = match.objects.get<Worm>(frame.worm).entity.block;
    const std::uint32_t layers = worm.collides_with;
    worm.collides_with = layer_bit(Layer::LANDSCAPE);
    static_cast<void>(move_to(match, frame.worm, Fixed::from_raw(frame.saved_x), Fixed::from_raw(frame.saved_y)));
    worm.collides_with = layers;
}

// With the route found: the worm stood at the spot, then at the place on
// the route farthest from the blast, and the blast counted again with it
// there. The place goes into the plan. Whether the worm fitted at both.
[[nodiscard]] bool run_away(MatchState& match, Computer& computer, const PlacedSearchFrame& frame) {
    const ComputerBlock& block = computer.block;
    ComputerPlan& plan = plan_into(computer, frame.into);
    const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(plan[PLACED_SPOT]));
    if (!move_to(match, frame.worm, Fixed::from_int(spot.x), Fixed::from_int(spot.y))) {
        return false;
    }

    const std::span<const ComputerSpot> route(block.route.data(), static_cast<std::size_t>(block.route_count));
    // WA.exe also gives up when no place is picked, which cannot happen:
    // the route search has found at least one.
    const std::int32_t place =
        pick_spot(match, block, frame.worm, route, plan[PLACED_FROM_X], plan[PLACED_FROM_Y], FAR_FROM_TARGET);

    const ComputerSpot& away = block.route.at(static_cast<std::size_t>(place));
    if (!move_to(match, frame.worm, Fixed::from_int(away.x), Fixed::from_int(away.y))) {
        return false;
    }

    const PlanDamage hurt = blast_damage(match, block, frame.worm, false, plan[PLACED_AT_X], plan[PLACED_AT_Y],
                                         plan[PLAN_SIZE], plan[PLACED_DAMAGE]);
    plan[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    plan[PLAN_OWN_DAMAGE] = hurt.own;
    plan[PLACED_ROUTE] = place;
    return true;
}

}  // namespace

std::optional<ComputerPlan> placed_plan(const MatchState& match, const ComputerBlock& block, ObjectId worm,
                                        Weapon weapon, const PlacedAim& aim) {
    if (wrapping_sub(aim.from_y, aim.at_y) > MOST_BELOW ||
        wrapping_add(wrapping_abs(wrapping_sub(aim.at_x, aim.from_x)),
                     wrapping_abs(wrapping_sub(aim.at_y, aim.from_y))) > MOST_APART) {
        return std::nullopt;
    }

    ComputerPlan plan{};
    plan[PLAN_WEAPON] = static_cast<std::int32_t>(std::to_underlying(weapon));
    plan[PLAN_WEAPON_DEF] = plan[PLAN_WEAPON];
    plan[PLAN_KIND] = static_cast<std::int32_t>(PlanKind::PLACED);
    plan[PLAN_SIZE] = aim.size;
    plan[PLACED_DAMAGE] = aim.damage;
    plan[PLACED_AT_X] = aim.from_x;
    plan[PLACED_AT_Y] = aim.from_y;
    plan[PLACED_FROM_X] = aim.from_x;
    plan[PLACED_FROM_Y] = aim.from_y;
    plan[PLACED_FACING] = aim.at_x > aim.from_x ? 1 : -1;
    plan[PLACED_SPOT] = -1;
    plan[PLACED_ROUTE] = -1;
    const PlanDamage hurt = blast_damage(match, block, worm, true, aim.from_x, aim.from_y, aim.size, aim.damage);
    plan[PLAN_ENEMY_DAMAGE] = hurt.enemy;
    plan[PLAN_OWN_DAMAGE] = hurt.own;
    return plan;
}

PlacedSearchFrame placed_search(Computer& computer, Weapon weapon, PlanInto into) {
    plan_into(computer, into)[PLAN_KIND] = 0;
    return PlacedSearchFrame{.weapon = static_cast<std::int32_t>(std::to_underlying(weapon)), .into = into};
}

// The search, with no pause of its own: the best spot, then the route
// search from it (which pauses), then the run away. A plan the worm cannot
// carry out loses its kind. It gives whether there is a plan.
Flowed step(PlacedSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;
    ComputerPlan& plan = plan_into(computer, frame.into);

    if (frame.at == 0) {
        frame.worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
        if (!best_spot(match, computer, frame)) {
            return give(0);
        }

        const EntityBlock& worm = match.objects.get<Worm>(frame.worm).entity.block;
        frame.saved_x = worm.x.raw();
        frame.saved_y = worm.y.raw();
        const ComputerSpot& spot = block.spots.at(static_cast<std::size_t>(plan[PLACED_SPOT]));
        frame.at = ROUTED;
        return call(computer, FindSpotsFrame{.x = to_fixed(spot.x), .y = to_fixed(spot.y), .route = 1});
    }

    if (returned(computer) == 0) {
        plan[PLAN_KIND] = 0;
        return give(0);
    }

    const bool ran = run_away(match, computer, frame);
    put_back(match, frame);
    if (!ran) {
        plan[PLAN_KIND] = 0;
        return give(0);
    }

    return give(1);
}

}  // namespace wh::sim
