// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- what a bot's team has its bench do in a match with crafting on:
// make a weapon it would play, or break down one it wouldn't. It is no part
// of the thought of a turn: it comes before it, from the match as it stands,
// once a turn or, where what the bench makes comes at once, a few times.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>

#include <cstdint>
#include <optional>

namespace wh::bot {

// How many turns in a hundred a team at `difficulty` has its bench make
// something, and break something down when it makes nothing: about Worms
// W.M.D's own computer players' chances.
struct CraftChance {
    std::int32_t make = 0;
    std::int32_t break_down = 0;
};

[[nodiscard]] CraftChance craft_chance(Difficulty difficulty);

// What `weapon` is worth to a team that has none: its recipe's parts, the
// rarer the more, and more for a KNOCK_OFF_ARTIST's weapons that push and a
// RECKLESS team's strongest. 0 for what the bot never plays.
[[nodiscard]] std::int32_t craft_worth(sim::Weapon weapon, Personality personality);

// How many orders at most a team gives its bench in one turn by the match's
// pace: the one the bench takes, or a few, so that a bot doesn't spend all it
// has the turn it gets it.
[[nodiscard]] std::int32_t most_orders(sim::CraftingPace pace);

// The order `team` (from 1) gives its bench next; none when it
// gives none, or no more this turn. `luck` is any random bits: they decide whether it uses its bench at
// all, and on Easy and Medium which of the things it could make it makes,
// where on Hard and Expert it makes the one worth the most.
[[nodiscard]] std::optional<sim::CraftOrder> craft_choice(const sim::MatchState& state, std::uint32_t team,
                                                          Difficulty difficulty, Personality personality,
                                                          std::uint32_t luck);

// The tool a turn moves its worm with: the crafted kind made after `tool` when
// the team has one to choose, else `tool`.
[[nodiscard]] Weapon tool_held(const sim::MatchState& state, std::uint32_t team, Weapon tool);

}  // namespace wh::bot
