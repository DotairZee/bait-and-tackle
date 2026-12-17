// SPDX-License-Identifier: GPL-3.0-or-later
// The team statistics a match adds to its saved teams once it is over.
#pragma once

#include <wh/assets/game_files/team.hh>
#include <wh/game/rounds/played_round.hh>
#include <wh/sim/setup/match_request.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>

namespace wh::game {

// A match team's figures added up over the match's rounds: the summary row
// WA.exe adds each round's worms to, with their kills and the allies they
// killed.
struct TeamTotals {
    // The enemy worms its worms killed.
    std::uint32_t kills = 0;
    // The worms of its own alliance its worms killed.
    std::uint32_t allies_killed = 0;

    bool operator==(const TeamTotals&) const = default;
};

// A match's totals, one row for each of its team slots, as WA keeps them from
// the match's first round on (the summary rows, cleared at the first launch
// only).
class MatchTotals {
public:
    // A round of the match ended: each of its teams' worms add to the row of
    // the first match team with its name. A team no match team names adds
    // nothing.
    void add_round(const PlayedRound& round);

    // The row of the match team in `slot` of the request (0 to 5).
    [[nodiscard]] const TeamTotals& team(std::size_t slot) const { return teams_.at(slot); }

    bool operator==(const MatchTotals&) const = default;

private:
    std::array<TeamTotals, std::tuple_size_v<decltype(sim::setup::MatchRequest::teams)>> teams_{};
};

// The match's results, as the end screens count them once a match is over: each
// team of `counted`, the match's request with its last round counted, that
// WA.exe takes for this machine's (its player is the request's local slot, or
// below zero) and from `store` (its place in the store is in it) adds one game
// won or lost and its row of `totals` to its saved team's statistics. A
// computer team's player is below zero on every machine, and its place is the
// place in the store of the machine that added it, so WA.exe adds another
// machine's computer team to the team at that place here; so does this. A team
// has won when its wins are `wins_needed` or more, both read as signed bytes,
// so every team has with none needed. The figures wrap as WA's dwords do.
// Nothing adds to the games drawn.
void count_match_statistics(std::span<assets::Team> store, const sim::setup::MatchRequest& counted,
                            std::int8_t wins_needed, const MatchTotals& totals);

// What WA.exe's Deathmatch screen adds to `team`, the saved team that played
// `round`, its match's only round, from the request's first slot: a game won
// when its wins are one or more, as a signed byte, else a game lost; and,
// when a team of the match has its name, its worms' kills and, as the
// statistic after them, the worms of the match's first team with no health
// left. All on the deathmatch column; the figures wrap as WA's dwords do.
void count_deathmatch_statistics(assets::Team& team, const PlayedRound& round);

}  // namespace wh::game
