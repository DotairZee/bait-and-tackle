// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/bot/crafting.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace wh::bot {

namespace {

using sim::CraftAction;
using sim::CraftOrder;

constexpr std::uint32_t HUNDRED = 100;
// What a part is worth, by sim::CraftingPart.
constexpr sim::PartCounts PART_WORTH{1, 2, 4, 8};
// How many times over a personality counts the weapons it likes.
constexpr std::int32_t LIKED = 3;
// The worth from which a weapon is one of the strongest.
constexpr std::int32_t STRONG = 24;

struct Thing {
    Weapon weapon = Weapon::NONE;
    std::int32_t worth = 0;
};

// A tool the bot plays: its worm gets to a better place with it, or away.
bool moves_with(Weapon weapon) {
    switch (ids::crafted_from(weapon)) {
    case Weapon::NINJA_ROPE:
    case Weapon::JET_PACK:
    case Weapon::TELEPORT:
    case Weapon::BLOW_TORCH:
    case Weapon::PNEUMATIC_DRILL:
    case Weapon::GIRDER:
    case Weapon::BUNGEE:
    case Weapon::PARACHUTE:
        return true;
    default:
        return false;
    }
}

// Bait & Tackle's kinds that hurt no worm themselves: the bot looks for harm
// done, so it gets nothing from them.
bool only_helps(Weapon weapon) {
    switch (weapon) {
    case Weapon::WORSHIP:
    case Weapon::ELECTROMAGNET:
    case Weapon::MARKED_FOR_DEATH:
    case Weapon::STEAL:
    case Weapon::EMERGENCY_TELEPORT:
        return true;
    default:
        return false;
    }
}

// Whether it knocks a worm away more than it hurts it.
bool pushes(Weapon weapon) {
    switch (ids::crafted_from(weapon)) {
    case Weapon::BASEBALL_BAT:
    case Weapon::FIRE_PUNCH:
    case Weapon::DRAGON_BALL:
    case Weapon::PROD:
    case Weapon::MINE_STRIKE:
        return true;
    default:
        return false;
    }
}

std::int32_t worth_of(const sim::PartCounts& parts) {
    std::int32_t worth = 0;
    for (std::size_t part = 0; part < parts.size(); ++part) {
        worth += parts.at(part) * PART_WORTH.at(part);
    }

    return worth;
}

bool takes(const sim::MatchState& state, std::uint32_t team, CraftAction action, Weapon weapon) {
    return sim::craft_refusal(state, {.team = static_cast<std::int32_t>(team), .action = action, .weapon = weapon}) ==
           sim::CraftRefusal::NONE;
}

std::size_t alliance_of(const sim::MatchState& state, std::uint32_t team) {
    return static_cast<std::uint8_t>(state.settings.roster.at(team - 1).alliance);
}

// What the bench could make for the team, each worth the less the more of it
// the alliance has.
std::vector<Thing> could_make(const sim::MatchState& state, std::uint32_t team, Personality personality) {
    std::vector<Thing> things;
    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        const Weapon weapon = sim::weapon_kind(kind);
        const std::int32_t worth = craft_worth(weapon, personality);
        if (worth > 0 && takes(state, team, CraftAction::MAKE, weapon)) {
            const std::int32_t held = sim::stock_count(state, alliance_of(state, team), weapon);
            things.push_back({.weapon = weapon, .worth = worth / (held + 1)});
        }
    }

    return things;
}

// What it holds and never plays.
std::vector<Thing> could_break_down(const sim::MatchState& state, std::uint32_t team, Personality personality) {
    std::vector<Thing> things;
    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        const Weapon weapon = sim::weapon_kind(kind);
        if (craft_worth(weapon, personality) == 0 && takes(state, team, CraftAction::BREAK_DOWN, weapon)) {
            things.push_back(
                {.weapon = weapon, .worth = worth_of(sim::parts_from(weapon).value_or(sim::PartCounts{}))});
        }
    }

    return things;
}

}  // namespace

CraftChance craft_chance(Difficulty difficulty) {
    switch (difficulty) {
    case Difficulty::EASY:
        return {.make = 30, .break_down = 10};
    case Difficulty::MEDIUM:
        return {.make = 60, .break_down = 30};
    case Difficulty::HARD:
        return {.make = 80, .break_down = 40};
    case Difficulty::EXPERT:
        break;
    }

    return {.make = 100, .break_down = 70};
}

std::int32_t most_orders(sim::CraftingPace pace) {
    constexpr std::int32_t MOST_AT_ONCE = 4;
    return pace == sim::CraftingPace::SAME_TURN ? MOST_AT_ONCE : 1;
}

Weapon tool_held(const sim::MatchState& state, std::uint32_t team, Weapon tool) {
    if (!state.setup.bt.crafting.on) {
        return tool;
    }

    const Weapon crafted = tool == Weapon::BLOW_TORCH ? Weapon::FULL_BLOW_TORCH
                           : tool == Weapon::TELEPORT ? Weapon::SAFE_TELEPORT
                                                      : tool;
    return can_choose(state, team, crafted) ? crafted : tool;
}

std::int32_t craft_worth(Weapon weapon, Personality personality) {
    const std::optional<sim::PartCounts> recipe = sim::recipe_of(weapon);
    if (!recipe || only_helps(weapon) || (!attacks_with(weapon) && !moves_with(weapon))) {
        return 0;
    }

    const std::int32_t worth = worth_of(*recipe);
    const bool liked = (personality == Personality::KNOCK_OFF_ARTIST && pushes(weapon)) ||
                       (personality == Personality::RECKLESS && worth >= STRONG) ||
                       (personality == Personality::TACTICAL && moves_with(weapon));
    return liked ? worth * LIKED : worth;
}

std::optional<sim::CraftOrder> craft_choice(const sim::MatchState& state, std::uint32_t team, Difficulty difficulty,
                                            Personality personality, std::uint32_t luck) {
    const sim::CraftingBench* bench = sim::bench_of(state, static_cast<std::int32_t>(team));
    if (bench == nullptr) {
        return std::nullopt;
    }

    const CraftChance chance = craft_chance(difficulty);
    const auto drawn = static_cast<std::int32_t>(luck % HUNDRED);
    const auto order = [team](CraftAction action, Weapon weapon) {
        return CraftOrder{.team = static_cast<std::int32_t>(team), .action = action, .weapon = weapon};
    };
    if (const std::vector<Thing> things = could_make(state, team, personality);
        !things.empty() && drawn < chance.make) {
        const Thing& chosen = lethal(difficulty) ? *std::ranges::max_element(things, {}, &Thing::worth)
                                                 : things.at((luck / HUNDRED) % things.size());
        return order(CraftAction::MAKE, chosen.weapon);
    }

    if (const std::vector<Thing> things = could_break_down(state, team, personality);
        !things.empty() && drawn < chance.break_down) {
        return order(CraftAction::BREAK_DOWN, std::ranges::max_element(things, {}, &Thing::worth)->weapon);
    }

    return std::nullopt;
}

}  // namespace wh::bot
