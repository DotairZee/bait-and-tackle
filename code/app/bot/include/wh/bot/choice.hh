// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- the plan a drill's turn plays: each plan tried in a rehearsal
// from the match as it stands, until the next turn starts, and judged by the
// match it left.
#pragma once

#include <wh/bot/item_plans.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <vector>

namespace wh::bot {

// The plan chosen, and what its rehearsal left: the teams' health and the
// match's checksum as the next turn starts (or as the round ends), which the
// match is compared with.
struct Tried {
    std::size_t hung_plans = 0;  // the plans that hung the worm on the Bungee's line
    std::size_t plan = 0;
    std::int64_t value = std::numeric_limits<std::int64_t>::min();
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    bool stopped = false;
    bool hung = false;
};

// A plan played on a rehearsal: the match as the next turn starts (or as
// the round ends), and the rehearsal itself, played on after a round's end
// for its end to count the dead.
struct Rehearsed {
    std::unique_ptr<Rehearsal> rehearsal;
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    std::int32_t frames = 0;  // the frames rehearsed
    bool stopped = false;     // the hands stopped at a step they could not do
    bool hung = false;        // the worm hung on the Bungee's line at some time
    bool ended = false;       // the round is over
    // How near the turn's weapons came to the enemy worms as they stood
    // when it began (nearest_shot()), until the next turn started; with
    // none seen in flight, as one that goes off as it leaves would: from
    // where the worm stood.
    std::int32_t closest = 0;
};

// `plan` played from `from` until the next turn starts or the round ends.
[[nodiscard]] Rehearsed rehearse(const Moment& from, const Plan& plan, Turn turn);

// Whether the turn `done` played keeps to `rules`: any does where the
// moment it was played from asked for no record of it (Moment::record).
[[nodiscard]] bool lawful(const RuleSet& rules, const Rehearsed& done);

// A shot's flight: how near the weapons `plan` let go of came to the enemy
// worms (as Rehearsed counts it), played only until they are gone, or
// FLIGHT_FRAMES after the hands rest, or the next turn starts. A far shot
// is aimed on flights, which take a few hundred frames where a turn played
// out takes several times that.
struct Flight {
    std::int32_t closest = 0;
    std::int32_t frames = 0;
    bool stopped = false;  // the hands stopped at a step they could not do
};

inline constexpr std::int32_t FLIGHT_FRAMES = 300;
[[nodiscard]] Flight fly(const Moment& from, const Plan& plan, Turn turn);

// Each plan in a rehearsal from `from`, played until the next turn starts:
// the best, by judge().
[[nodiscard]] Tried choose(const Moment& from, std::span<const Plan> plans, Weapon weapon, Use use, Turn turn);

// The aims the rope catches at from where the worm stands: each thrown in a
// rehearsal until it hangs the worm or falls.
[[nodiscard]] std::vector<RopeAim> rope_catches(const Moment& from, Turn turn);

}  // namespace wh::bot
