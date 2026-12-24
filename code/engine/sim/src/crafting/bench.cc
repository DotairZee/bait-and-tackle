// SPDX-License-Identifier: GPL-3.0-or-later
#include <crafting/bench.hh>

#include <match/draws.hh>
#include <teams/team_records.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/match_setup.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>

namespace wh::sim {

namespace {

// The chance in a hundred that a crate of parts falls after a turn, by
// PartSupply.
constexpr std::array<std::uint32_t, PART_SUPPLIES> CRATE_PERCENT{0, 5, 10, 25};

// How many of a part a crate holds when it holds any.
struct PartRange {
    std::int32_t least = 0;
    std::int32_t most = 0;
};

// By PartSupply, then by CraftingPart.
constexpr std::array<std::array<PartRange, CRAFTING_PARTS>, PART_SUPPLIES> CRATE_PARTS{{
    {},
    {{{.least = 2, .most = 6}, {.least = 1, .most = 3}, {.least = 1, .most = 1}, {.least = 1, .most = 1}}},
    {{{.least = 2, .most = 8}, {.least = 2, .most = 4}, {.least = 1, .most = 2}, {.least = 1, .most = 1}}},
    {{{.least = 3, .most = 9}, {.least = 3, .most = 5}, {.least = 2, .most = 3}, {.least = 1, .most = 2}}},
}};

// The chance in a hundred that a crate holds each part, by CraftingPart.
constexpr std::array<std::uint32_t, CRAFTING_PARTS> PART_PERCENT{100, 75, 50, 20};

constexpr std::uint32_t PERCENT = 100;

// A number under `bound` from one draw.
std::uint32_t draw_under(MatchState& match, std::uint32_t bound) { return (draw_match_random(match) >> 8) % bound; }

bool in_match(const MatchState& match, std::int32_t team) {
    return team >= 1 && static_cast<std::uint32_t>(team) <= match.data.teams.team_count;
}

CraftingBench& alliance_bench(MatchState& match, std::uint32_t team) {
    return match.bt.crafting.benches.at(static_cast<std::size_t>(alliance_of(match, team)));
}

void add_parts(PartCounts& parts, const PartCounts& more) {
    std::ranges::transform(parts, more, parts.begin(),
                           [](std::int32_t one, std::int32_t other) { return math::wrapping_add(one, other); });
}

// The alliance has one more of what its bench made.
void hand_over(MatchState& match, std::uint32_t team, Weapon made) {
    std::int32_t& held = ammo_count(match, static_cast<std::size_t>(alliance_of(match, team)), made);
    // A crate may have made it endless meanwhile.
    held = held < 0 ? held : math::wrapping_add(held, 1);
}

}  // namespace

const CraftingBench* bench_of(const MatchState& match, std::int32_t team) {
    if (!in_match(match, team)) {
        return nullptr;
    }

    return &match.bt.crafting.benches.at(
        static_cast<std::size_t>(alliance_of(match, static_cast<std::uint32_t>(team))));
}

bool craftable(const MatchState& match, Weapon weapon) {
    // Under a roof WA keeps out what falls from the sky: the kinds its
    // built-in table leaves for a scheme to define.
    return recipe_of(weapon).has_value() &&
           !(match.setup.has_border && weapon_def(match.setup, crafted_from(weapon)).defined == 0);
}

CraftRefusal craft_refusal(const MatchState& match, const CraftOrder& order) {
    if (!match.setup.bt.crafting.on || !in_match(match, order.team)) {
        return CraftRefusal::OFF;
    }

    const auto team = static_cast<std::uint32_t>(order.team);
    if (match.data.teams.teams.at(team - 1).eliminated != 0) {
        return CraftRefusal::OFF;
    }

    if (!recipe_of(order.weapon)) {
        return CraftRefusal::NO_RECIPE;
    }

    const auto alliance = static_cast<std::size_t>(alliance_of(match, team));
    const CraftingBench& bench = match.bt.crafting.benches.at(alliance);
    const std::int32_t held = ammo_count(match, alliance, order.weapon);

    switch (order.action) {
    case CraftAction::MAKE:
        if (!craftable(match, order.weapon)) {
            return CraftRefusal::NO_RECIPE;
        }

        if (held < 0) {
            return CraftRefusal::ENDLESS;
        }

        if (bench.used != 0) {
            return CraftRefusal::BENCH_USED;
        }

        return std::ranges::equal(bench.parts, recipe_of(order.weapon).value_or(PartCounts{}), std::greater_equal{})
                   ? CraftRefusal::NONE
                   : CraftRefusal::TOO_FEW_PARTS;
    case CraftAction::BREAK_DOWN:
        if (held < 0) {
            return CraftRefusal::ENDLESS;
        }

        if (held == 0) {
            return CraftRefusal::NONE_LEFT;
        }

        return bench.used != 0 ? CraftRefusal::BENCH_USED : CraftRefusal::NONE;
    }

    // An action no version of this game sends.
    return CraftRefusal::NO_RECIPE;
}

void lay_out_benches(MatchState& match) {
    match.bt.crafting = {};
    if (!match.setup.bt.crafting.on) {
        return;
    }

    for (CraftingBench& bench : match.bt.crafting.benches) {
        bench.parts = starting_parts(match.setup.bt.crafting.starting_parts);
    }
}

void take_craft_order(MatchState& match, const CraftOrder& order) {
    if (!match.setup.bt.crafting.on || !in_match(match, order.team)) {
        return;
    }

    const auto team = static_cast<std::uint32_t>(order.team);
    CraftingBench& bench = alliance_bench(match, team);
    if (order.number != bench.next_order) {
        return;
    }

    // Refused, its number is spent all the same: a copy of it that comes
    // later may not be taken after all.
    bench.next_order = (bench.next_order + 1) % ORDER_NUMBERS;
    if (craft_refusal(match, order) != CraftRefusal::NONE) {
        return;
    }

    const bool waits = match.setup.bt.crafting.pace == CraftingPace::WAIT_A_TURN;
    bench.used = waits ? 1 : 0;

    if (order.action == CraftAction::MAKE) {
        const PartCounts cost = recipe_of(order.weapon).value_or(PartCounts{});
        std::ranges::transform(bench.parts, cost, bench.parts.begin(), std::minus{});
        if (waits) {
            bench.making = order.weapon;
        } else {
            hand_over(match, team, order.weapon);
        }

        return;
    }

    --ammo_count(match, static_cast<std::size_t>(alliance_of(match, team)), order.weapon);
    add_parts(bench.parts, parts_from(order.weapon).value_or(PartCounts{}));
}

Weapon open_bench(MatchState& match, std::uint32_t team) {
    if (!match.setup.bt.crafting.on) {
        return Weapon::NONE;
    }

    CraftingBench& bench = alliance_bench(match, team);
    bench.used = 0;
    const Weapon made = bench.making;
    bench.making = Weapon::NONE;

    if (made != Weapon::NONE) {
        hand_over(match, team, made);
    }

    return made;
}

bool part_crate_due(MatchState& match) {
    const CraftingSetup& crafting = match.setup.bt.crafting;
    if (!crafting.on || crafting.part_crates == PartSupply::NONE) {
        return false;
    }

    return draw_under(match, PERCENT) < CRATE_PERCENT.at(static_cast<std::size_t>(crafting.part_crates));
}

PartCounts open_part_crate(MatchState& match, std::uint32_t team) {
    const auto& ranges = CRATE_PARTS.at(static_cast<std::size_t>(match.setup.bt.crafting.part_crates));
    PartCounts parts{};
    for (std::size_t part = 0; part < CRAFTING_PARTS; ++part) {
        // Two draws a part, whether it comes or not.
        const bool comes = draw_under(match, PERCENT) < PART_PERCENT.at(part);
        const PartRange& range = ranges.at(part);
        const std::uint32_t over = draw_under(match, static_cast<std::uint32_t>(range.most - range.least + 1));
        parts.at(part) = comes ? range.least + static_cast<std::int32_t>(over) : 0;
    }

    add_parts(alliance_bench(match, team).parts, parts);
    return parts;
}

}  // namespace wh::sim
