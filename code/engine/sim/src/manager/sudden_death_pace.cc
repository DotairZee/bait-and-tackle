// SPDX-License-Identifier: GPL-3.0-or-later
#include <manager/sudden_death_pace.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace wh::sim {

namespace {

constexpr std::uint32_t NEAR_SECONDS = 180;
constexpr std::uint32_t MS_A_SECOND = 1000;

struct Alive {
    std::int32_t worms = 0;
    std::int32_t teams = 0;
};

Alive count_alive(const MatchState& match) {
    Alive alive;
    for (const TeamRecord& team : std::span(match.data.teams.teams).first(match.data.teams.team_count)) {
        if (team.eliminated != 0) {
            continue;
        }

        const auto worms =
            std::ranges::count_if(std::span(team.worms).first(static_cast<std::size_t>(std::max(team.worm_count, 0))),
                                  [](const auto& worm) { return worm.health > 0; });
        alive.worms += static_cast<std::int32_t>(worms);
        alive.teams += worms > 0 ? 1 : 0;
    }

    return alive;
}

// The square root of `value`, rounded down.
std::uint64_t whole_root(std::uint64_t value) {
    std::uint64_t root = 0;
    for (std::uint64_t bit = std::uint64_t{1} << 31U; bit != 0; bit >>= 1U) {
        const std::uint64_t next = root | bit;
        if (next * next <= value) {
            root = next;
        }
    }

    return root;
}

// The turns the rule waits for: those of the round so far, or for STALEMATE
// those since a worm died.
std::int64_t turns_left(const MatchState& match) {
    const SuddenDeathRule& rule = match.setup.bt.sudden_death;
    const SuddenDeathCount& count = match.bt.sudden_death;
    const std::int64_t turns = std::max(rule.turns, 1);
    switch (rule.start) {
    case SuddenDeathStart::WORM_TURNS:
        return (turns * count.worms) - count.turns;
    case SuddenDeathStart::TEAM_TURNS:
        return (turns * count.teams) - count.turns;
    case SuddenDeathStart::STALEMATE: {
        // A worm that died in the turn just played starts the count again.
        const Alive alive = count_alive(match);
        return (turns * alive.teams) - (alive.worms < count.alive ? 0 : count.quiet_turns);
    }
    case SuddenDeathStart::ROUND_TIME:
    case SuddenDeathStart::WORM_TIME:
    case SuddenDeathStart::SOFT_TIME:
        break;
    }

    return 0;
}

}  // namespace

std::uint32_t start_sudden_death_pace(MatchState& match, std::uint32_t round_ms) {
    const SuddenDeathRule& rule = match.setup.bt.sudden_death;
    if (rule == SuddenDeathRule{}) {
        return round_ms;
    }

    const Alive alive = count_alive(match);
    match.bt.sudden_death = {.worms = alive.worms, .teams = alive.teams, .alive = alive.worms};
    if (alive.worms <= PACED_WORMS) {
        return round_ms;
    }

    const auto worms = static_cast<std::uint64_t>(alive.worms);
    std::uint64_t paced = round_ms;
    if (rule.start == SuddenDeathStart::WORM_TIME) {
        paced = paced * worms / PACED_WORMS;
    } else if (rule.start == SuddenDeathStart::SOFT_TIME) {
        paced = whole_root(paced * paced * worms / PACED_WORMS);
    }

    // The clock is read as a signed number.
    constexpr auto MOST = static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max());
    return static_cast<std::uint32_t>(std::min(paced, MOST));
}

bool sudden_death_waits_for_turns(const MatchState& match) {
    const SuddenDeathStart start = match.setup.bt.sudden_death.start;
    return start == SuddenDeathStart::WORM_TURNS || start == SuddenDeathStart::TEAM_TURNS ||
           start == SuddenDeathStart::STALEMATE;
}

bool round_time_over(const MatchState& match, const ManagerTurnBlock& turn) {
    return turn.round_time_left_ms == 0 && turns_left(match) <= 0;
}

bool sudden_death_due(const MatchState& match, const ManagerTurnBlock& turn) {
    return sudden_death_waits_for_turns(match) && !match.settings.no_team_draw_after_delay && turn.sudden_death == 0 &&
           turn.sudden_death_turns == 0 && round_time_over(match, turn);
}

bool sudden_death_near(const MatchState& match, const ManagerTurnBlock& turn) {
    if (!sudden_death_waits_for_turns(match)) {
        return turn.round_time_left_ms != 0 && turn.round_time_left_ms / MS_A_SECOND < NEAR_SECONDS;
    }

    // Nobody knows when the next worm dies.
    return match.setup.bt.sudden_death.start != SuddenDeathStart::STALEMATE && turn.sudden_death == 0 &&
           turn.round_time_left_ms / MS_A_SECOND < NEAR_SECONDS && turns_left(match) <= count_alive(match).teams;
}

bool count_sudden_death_turn(MatchState& match, const ManagerTurnBlock& turn) {
    const SuddenDeathRule& rule = match.setup.bt.sudden_death;
    if (rule == SuddenDeathRule{}) {
        return true;
    }

    SuddenDeathCount& count = match.bt.sudden_death;
    const Alive alive = count_alive(match);
    if (turn.cursors.placing_worms == 0) {
        count.turns += 1;
        count.quiet_turns = alive.worms < count.alive ? 1 : count.quiet_turns + 1;
        count.alive = alive.worms;
    }

    if (!rule.water_by_round) {
        return true;
    }

    // The water rose as sudden death started.
    count.dry_turns = turn.sudden_death == 0 ? 0 : count.dry_turns + 1;
    if (count.dry_turns < alive.teams) {
        return false;
    }

    count.dry_turns = 0;
    return true;
}

}  // namespace wh::sim
