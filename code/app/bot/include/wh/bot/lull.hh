// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- a team's turns that got nowhere: how many of its own in a row
// hurt next to nobody, and where its worms ended them with no shot at an
// enemy worm. All of it is what any player at the match sees.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::bot {

// The places a team remembers, the latest.
inline constexpr std::size_t MOST_STOOD = 6;

struct Lull {
    // The team's own turns in a row, up to now, that cost the other teams
    // less health than a reasonable attack does (judge.hh).
    std::int32_t turns = 0;
    // Where its worms ended those turns with no enemy worm in clear sight.
    std::vector<Place> stood;
};

// Every team's lull through a match.
class Lulls {
public:
    // The turn before `next` is over: the match as `next` starts.
    void note(const sim::MatchState& state, Turn next);

    // The lull of `team` (from 1).
    [[nodiscard]] Lull of(std::uint32_t team) const;

private:
    // The match's last turn, and each team's health as it started.
    Turn before_;
    std::vector<std::int32_t> health_;
    std::vector<Lull> lulls_;  // by the team's number less one
};

}  // namespace wh::bot
