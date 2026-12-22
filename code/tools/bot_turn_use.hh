// SPDX-License-Identifier: GPL-3.0-or-later
// wh::tools -- what a turn changed for its worm, whoever played it: how far it
// went, its cover, its way to the enemy and its shot before and after, and
// what it took or left on the map. So the turns that hurt nobody can be told
// apart: gone to cover, toward the fight, for a crate, or idle.
#pragma once

#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/sim/checksum/match_checksum.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <string>

namespace wh::tools {

// How the worm of a turn stands, and what the turn may change on the map.
struct Standing {
    bot::Place at;
    std::int64_t cover = 0;  // bot::shelter_value()
    std::int64_t way = 0;    // bot::approach_value()
    std::int32_t seen = 0;   // the enemy worms with a clear line to it
    std::int32_t crates_taken = 0;
    std::size_t mines = 0;
    std::uint32_t land = 0;  // the landscape's checksum
};

[[nodiscard]] inline Standing standing(const sim::MatchState& state, bot::Turn turn) {
    const sim::Worm* const worm = bot::worm_of(state, turn.team, turn.worm);
    return {.at = worm == nullptr ? bot::Place{} : bot::place_of(*worm),
            .cover = bot::shelter_value(state, turn),
            .way = bot::approach_value(state, turn),
            .seen = std::ranges::fold_left(bot::seen_by(state, turn), 0, std::plus{}),
            .crates_taken = bot::crates_taken(state),
            .mines = bot::mines(state).size(),
            .land = sim::landscape_checksum(state.landscape)};
}

// `before` to `after` in words, for a report a script can read.
[[nodiscard]] inline std::string turn_use(const Standing& before, const Standing& after) {
    return std::format("moved {} px, cover {} to {}, way {} to {}, sees {} to {}, {} crates taken, mines {:+}, land {}",
                       bot::distance(before.at, after.at), before.cover, after.cover, before.way, after.way,
                       before.seen, after.seen, after.crates_taken - before.crates_taken,
                       static_cast<std::ptrdiff_t>(after.mines) - static_cast<std::ptrdiff_t>(before.mines),
                       before.land == after.land ? "as it was" : "changed");
}

}  // namespace wh::tools
