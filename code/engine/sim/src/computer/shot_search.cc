// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's search for its shot. It tries lists of weapons in WA.exe's
// order. From each list it draws up to four weapons, weighed by their count
// and preference, and searches each in its own way. The first plan a list
// gives is weighed against the best plan so far.
#include <computer/shot_search.hh>

#include <computer/computer.hh>
#include <computer/places.hh>
#include <computer/plans.hh>
#include <computer/shot_picture.hh>
#include <computer/thinking.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/match_setup.hh>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace wh::sim {

namespace {

using math::wrapping_add;
using math::wrapping_mul;

// The answers' words the search reads.
constexpr std::size_t TEAM_CHOICE_OPEN_WORD = 3;  // the team may still choose its weapon
constexpr std::size_t TEAM_WEAPON_WORD = 4;
constexpr std::size_t TEAM_WEAPON_TAKEN_WORD = 5;  // the team took its weapon this turn
constexpr std::size_t GAME_SUDDEN_DEATH_WORD = 3;
constexpr std::size_t GAME_TURN_WORM_WORD = 8;
constexpr std::size_t WORM_FIXED_WEAPON_WORD = 15;  // the worm's own weapon, from its roster record

// The search's lists, in WA.exe's order of use.
enum class ShotList : std::int32_t {
    FIXED,  // the worm's own weapon alone
    BAZOOKA,
    GRENADE,
    PLACED,
    SHOTGUN,
    FIRE_PUNCH,
    AIR_STRIKE,
    EVERY,
};

constexpr std::array BAZOOKA_LIST{Weapon::BAZOOKA};
constexpr std::array GRENADE_LIST{Weapon::GRENADE};
constexpr std::array PLACED_LIST{Weapon::DYNAMITE, Weapon::MINE};
constexpr std::array SHOTGUN_LIST{Weapon::SHOTGUN};
constexpr std::array FIRE_PUNCH_LIST{Weapon::FIRE_PUNCH};
constexpr std::array AIR_STRIKE_LIST{Weapon::AIR_STRIKE};
constexpr std::array EVERY_LIST{Weapon::UZI,          Weapon::SHOTGUN,     Weapon::HANDGUN,      Weapon::MINIGUN,
                                Weapon::FIRE_PUNCH,   Weapon::BAZOOKA,     Weapon::GRENADE,      Weapon::PETROL_BOMB,
                                Weapon::CLUSTER_BOMB, Weapon::BANANA_BOMB, Weapon::HOLY_GRENADE, Weapon::MING_VASE,
                                Weapon::DYNAMITE,     Weapon::MINE,        Weapon::DONKEY,       Weapon::MB_BOMB,
                                Weapon::AIR_STRIKE,   Weapon::CARPET_BOMB, Weapon::SHEEP_STRIKE, Weapon::POSTAL_STRIKE,
                                Weapon::NAPALM_STRIKE};

// A count above the most, or one below 0 (any number), counts as the most.
constexpr std::int32_t MOST_COUNTED = 20;
constexpr std::int32_t TRIES = 4;

// A draw is the generator's middle 16 bits.
constexpr std::uint32_t DRAW_SHIFT = 8;
constexpr std::uint32_t DRAW_MASK = 0xFFFF;
constexpr std::uint32_t BAZOOKA_FIRST_BIT = 0x10000;
constexpr std::int32_t WHOLE_RANGE = 0x10000;

// Water close on both sides of the worm: the fire punch is not tried.
constexpr std::int32_t WATER_RISK_LIMIT = 0x10000;

// The own side's harm is cut by (skill / 3 + 120 - level) / (skill / 3 + 120),
// and a plan is kept while it is below the enemies' harm over
// (8 - worms alive) * 6 / 8 + 2.
constexpr std::int32_t SKILL_PART = 3;
constexpr std::int32_t SKILL_BASE = 120;
constexpr std::int32_t FULL_TEAM = 8;
constexpr std::int32_t HARM_SCALE = 6;
constexpr std::int32_t HARM_BASE = 2;

// The search's steps.
constexpr std::int32_t FIRST_LAUNCHER = 1;
constexpr std::int32_t SECOND_LAUNCHER = 2;
constexpr std::int32_t PLACED_STEP = 3;
constexpr std::int32_t SHOTGUN_STEP = 4;
constexpr std::int32_t FIRE_PUNCH_STEP = 5;
constexpr std::int32_t AIR_STRIKE_STEP = 6;
constexpr std::int32_t TAKEN_WEAPON = 7;
constexpr std::int32_t FINISHED = 8;

[[nodiscard]] std::int32_t quotient(std::int32_t a, std::int32_t b) {
    const std::optional<std::int32_t> result = math::divide(a, b);
    assert(result.has_value());
    return result.value();
}

[[nodiscard]] std::span<const Weapon> list_of(ShotList list) {
    switch (list) {
    case ShotList::BAZOOKA:
        return BAZOOKA_LIST;
    case ShotList::GRENADE:
        return GRENADE_LIST;
    case ShotList::PLACED:
        return PLACED_LIST;
    case ShotList::SHOTGUN:
        return SHOTGUN_LIST;
    case ShotList::FIRE_PUNCH:
        return FIRE_PUNCH_LIST;
    case ShotList::AIR_STRIKE:
        return AIR_STRIKE_LIST;
    default:
        return EVERY_LIST;
    }
}

[[nodiscard]] Flowed try_list(Computer& computer, ShotList list, const ShotSearchFrame& frame,
                              std::int32_t forced = 0) {
    return call(computer,
                WeaponListFrame{.list = static_cast<std::int32_t>(list), .forced = forced, .random = frame.random});
}

// The plan found replaces the best when the best is not at least as good:
// with the generator the search began with and the turn's worm.
void keep_if_better(Computer& computer, MatchState& match, std::uint32_t random) {
    ComputerBlock& block = computer.block;
    if (!plan_at_least_as_good(match, block, computer.run.candidate, block.plan)) {
        block.plan = computer.run.candidate;
        block.plan[PLAN_RANDOM] = static_cast<std::int32_t>(random);
        block.plan[PLAN_WORM] = block.game_answer[GAME_TURN_WORM_WORD];
    }
}

// A plan that hurts no ally, hurts an enemy, and has a kind.
[[nodiscard]] bool clean_hit(const ComputerPlan& plan) {
    return plan[PLAN_KIND] != 0 && plan[PLAN_OWN_DAMAGE] == 0 && plan[PLAN_ENEMY_DAMAGE] != 0;
}

// The thrown and launched weapons, which the throw search plans.
constexpr std::array THROWN_WEAPONS{Weapon::BAZOOKA,     Weapon::GRENADE,      Weapon::CLUSTER_BOMB,
                                    Weapon::BANANA_BOMB, Weapon::SUPER_BANANA, Weapon::HOLY_GRENADE,
                                    Weapon::PETROL_BOMB};

// The guns, which the line search plans.
constexpr std::array GUNS{Weapon::SHOTGUN, Weapon::HANDGUN, Weapon::UZI, Weapon::MINIGUN};

// The close-combat weapons, which the close-combat search plans.
constexpr std::array CLOSE_WEAPONS{Weapon::FIRE_PUNCH, Weapon::DRAGON_BALL, Weapon::KAMIKAZE, Weapon::PROD,
                                   Weapon::BASEBALL_BAT};

// The placed weapons, which the placed search plans.
constexpr std::array PLACED_WEAPONS{Weapon::DYNAMITE, Weapon::MINE, Weapon::MING_VASE};

// The strikes, which the strike search plans.
constexpr std::array STRIKES{Weapon::AIR_STRIKE,   Weapon::NAPALM_STRIKE, Weapon::POSTAL_STRIKE, Weapon::MB_BOMB,
                             Weapon::SHEEP_STRIKE, Weapon::CARPET_BOMB,   Weapon::DONKEY};

}  // namespace

void gather_weapons(std::vector<WeaponDraw>& draws, const MatchState& match, std::int32_t team,
                    std::span<const Weapon> list) {
    draws.clear();
    for (const Weapon weapon : list) {
        std::int32_t count = available_ammo(match, static_cast<std::uint32_t>(team), weapon);
        if (count == 0) {
            continue;
        }

        if (count < 0 || count > MOST_COUNTED) {
            count = MOST_COUNTED;
        }

        // WA.exe also leaves out a weapon already listed and any past 71;
        // no list here repeats one or is that long.
        const std::int32_t weight = wrapping_mul(count + 1, weapon_def(match.setup, weapon).computer_weight);
        if (weight > 0) {
            draws.push_back({.weapon = static_cast<std::int32_t>(std::to_underlying(weapon)), .weight = weight});
        }
    }
}

std::optional<std::int32_t> draw_weapon(const std::vector<WeaponDraw>& draws, std::uint32_t draw) {
    std::int32_t total = 0;
    for (const WeaponDraw& entry : draws) {
        total = wrapping_add(total, entry.weight);
    }

    const auto value = static_cast<std::int32_t>(draw & DRAW_MASK);
    std::int32_t sum = 0;
    for (const WeaponDraw& entry : draws) {
        sum = wrapping_add(sum, entry.weight);
        if (value < quotient(wrapping_mul(sum, WHOLE_RANGE), total)) {
            return entry.weapon;
        }
    }

    return std::nullopt;
}

std::int32_t next_enemy(const MatchState& match, std::int32_t team, std::size_t from) {
    const auto slots = match.world.entities.slots();
    for (std::size_t index = from; index < slots.size(); ++index) {
        const ObjectId id = slots[index];
        if (id == NO_OBJECT) {
            continue;
        }

        const auto* const worm = std::get_if<Worm>(&match.objects.at(id).kind);
        if (worm == nullptr || worm->entity.block.layer != Layer::STANDING_WORMS ||
            static_cast<std::int32_t>(worm->block.team) == team) {
            continue;
        }

        return static_cast<std::int32_t>(index);
    }

    return -1;
}

bool own_harm_allowed(const ComputerBlock& block, ComputerPlan& plan) {
    const std::int32_t whole = quotient(block.skill, SKILL_PART) + SKILL_BASE;
    plan[PLAN_OWN_DAMAGE] = quotient(wrapping_mul(whole - block.level, plan[PLAN_OWN_DAMAGE]), whole);
    if (plan[PLAN_OWN_DAMAGE] == 0) {
        return true;
    }

    const std::int32_t share = quotient((FULL_TEAM - block.worms_alive) * HARM_SCALE, FULL_TEAM) + HARM_BASE;
    if (plan[PLAN_OWN_DAMAGE] < quotient(plan[PLAN_ENEMY_DAMAGE], share)) {
        return true;
    }

    plan[PLAN_KIND] = 0;
    return false;
}

// The search: nothing while the team may not choose its weapon. A weapon
// the team already took this turn is searched alone, straight into the
// plan. Otherwise the worm's own weapon, if it has one, alone; or else the
// Bazooka and the Grenade (either first, by a draw), Dynamite and the Mine,
// the Shotgun, the Fire Punch unless water is near on both sides and a
// clean hit is already found, the Air Strike, and then every weapon unless
// a clean hit is found. Two of WA.exe's choices step the match's own
// generator.
Flowed step(ShotSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;
    const ComputerPlan& plan = block.plan;

    switch (frame.at) {
    case 0: {
        frame.random = block.random;
        if (block.team_answer[TEAM_CHOICE_OPEN_WORD] == 0) {
            return give(0);
        }

        const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
        computer.run.picture = shot_picture(match, worm);
        if (block.team_answer[TEAM_WEAPON_TAKEN_WORD] != 0) {
            frame.at = TAKEN_WEAPON;
            return call(computer,
                        WeaponSearchFrame{.weapon = block.team_answer[TEAM_WEAPON_WORD], .into = PlanInto::PLAN});
        }

        const std::int32_t fixed = block.worm_answer[WORM_FIXED_WEAPON_WORD];
        if (fixed != 0) {
            frame.at = FINISHED;
            return try_list(computer, ShotList::FIXED, frame, fixed);
        }

        frame.bazooka_first = (step_computer_random(block) & BAZOOKA_FIRST_BIT) != 0 ? 1 : 0;
        frame.at = FIRST_LAUNCHER;
        return try_list(computer, frame.bazooka_first != 0 ? ShotList::BAZOOKA : ShotList::GRENADE, frame);
    }
    case FIRST_LAUNCHER:
        frame.at = SECOND_LAUNCHER;
        return try_list(computer, frame.bazooka_first != 0 ? ShotList::GRENADE : ShotList::BAZOOKA, frame);
    case SECOND_LAUNCHER:
        frame.at = PLACED_STEP;
        return try_list(computer, ShotList::PLACED, frame);
    case PLACED_STEP:
        frame.at = SHOTGUN_STEP;
        return try_list(computer, ShotList::SHOTGUN, frame);
    case SHOTGUN_STEP: {
        const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
        const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
        const std::int32_t x = at.x.raw() >> 16;
        const std::int32_t y = at.y.raw() >> 16;
        const std::int32_t left = water_risk(match, x, y, -1);
        const std::int32_t right = water_risk(match, x, y, 1);
        frame.at = FIRE_PUNCH_STEP;
        if (clean_hit(plan) && wrapping_add(left, right) <= WATER_RISK_LIMIT) {
            static_cast<void>(draw_match_random(match));
            break;
        }

        return try_list(computer, ShotList::FIRE_PUNCH, frame);
    }
    case FIRE_PUNCH_STEP:
        frame.at = AIR_STRIKE_STEP;
        if (!clean_hit(plan)) {
            return try_list(computer, ShotList::AIR_STRIKE, frame);
        }

        static_cast<void>(step_computer_random(block));
        if (block.game_answer[GAME_SUDDEN_DEATH_WORD] != 0) {
            return try_list(computer, ShotList::AIR_STRIKE, frame);
        }

        break;
    case AIR_STRIKE_STEP:
        frame.at = FINISHED;
        if (plan[PLAN_KIND] != 0) {
            if (plan[PLAN_ENEMY_DAMAGE] == 0) {
                static_cast<void>(draw_match_random(match));
            }

            if (clean_hit(plan)) {
                break;
            }
        }

        return try_list(computer, ShotList::EVERY, frame);
    case TAKEN_WEAPON:
        if (returned(computer) != 0) {
            block.plan[PLAN_RANDOM] = static_cast<std::int32_t>(frame.random);
            block.plan[PLAN_WORM] = block.game_answer[GAME_TURN_WORM_WORD];
        }

        frame.at = FINISHED;
        break;
    default:
        computer.run.picture = {};
        return give(0);
    }

    return step(frame, computer, delivery);
}

// A list: its weapons gathered, then up to four drawn, each taken off the
// list as it is drawn. The first whose search gives a plan is weighed
// against the best plan, and the list ends.
Flowed step(WeaponListFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    if (frame.at == 0) {
        const auto list = static_cast<ShotList>(frame.list);
        if (list == ShotList::FIXED) {
            if (static_cast<std::uint32_t>(frame.forced) >= WEAPON_COUNT) {
                // WA.exe reads its tables past their end for it.
                match.unported.note("a computer worm's own weapon past the weapon table");
                return give(0);
            }

            const std::array forced{weapon_kind(frame.forced)};
            gather_weapons(computer.run.choices, match, block.team, forced);
        } else {
            gather_weapons(computer.run.choices, match, block.team, list_of(list));
        }

        frame.tries = TRIES;
    } else {
        if (returned(computer) != 0) {
            keep_if_better(computer, match, frame.random);
            return give(0);
        }

        --frame.tries;
        if (frame.tries == 0) {
            return give(0);
        }
    }

    const std::optional<std::int32_t> drawn =
        draw_weapon(computer.run.choices, step_computer_random(block) >> DRAW_SHIFT);
    if (!drawn.has_value()) {
        return give(0);
    }

    std::vector<WeaponDraw>& choices = computer.run.choices;
    choices.erase(std::ranges::find(choices, drawn.value(), &WeaponDraw::weapon));
    frame.at = 1;
    return call(computer, WeaponSearchFrame{.weapon = drawn.value(), .into = PlanInto::CANDIDATE});
}

// A weapon's search by its kind. A plan found then has its own side's harm
// cut by the computer's skill and level, and is given up when that is too
// much beside the enemies' harm; the fewer worms the team has left, the
// more it takes.
Flowed step(WeaponSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    if (frame.at == 0) {
        const Weapon weapon = weapon_kind(frame.weapon);
        if (std::ranges::contains(THROWN_WEAPONS, weapon)) {
            frame.at = 1;
            return call(computer, throw_search(match, computer, weapon, frame.into));
        }

        if (std::ranges::contains(GUNS, weapon)) {
            frame.at = 1;
            return call(computer, line_search(computer, weapon, frame.into));
        }

        if (std::ranges::contains(CLOSE_WEAPONS, weapon)) {
            frame.at = 1;
            return call(computer, close_search(computer, weapon, frame.into));
        }

        if (std::ranges::contains(PLACED_WEAPONS, weapon)) {
            frame.at = 1;
            return call(computer, placed_search(computer, weapon, frame.into));
        }

        if (std::ranges::contains(STRIKES, weapon)) {
            frame.at = 1;
            return call(computer, strike_search(computer, weapon, frame.into));
        }

        return give(0);
    }

    const std::int32_t found = returned(computer);
    if (found == 0) {
        return give(0);
    }

    return give(own_harm_allowed(block, plan_into(computer, frame.into)) ? found : 0);
}

}  // namespace wh::sim
