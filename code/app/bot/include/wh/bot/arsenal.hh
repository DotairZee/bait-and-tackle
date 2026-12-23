// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- a turn of a real match: the bot picks its own item from what
// its team can choose, where to use it from and how, within a budget of
// rehearsed frames. First it finds the places its worm can get to (reach.hh)
// by walking, jumping, the Ninja Rope and the other ways to travel. Then it
// aims the shots from where the worm stands, on flights that end where the
// shot lands: each coarse aim and power flown, the nearest to an enemy worm
// refined a step at a time, and those near enough played out. A coarse try
// of the other items' plans follows, those that may hurt an enemy worm
// first, among them the turns that only move the worm; and then the shots
// and blows from the best places it can get to. The best few attacks are
// tuned a step at a time (the aim, the power, a walk, a fuse, a point), and
// played on to the best covered place the worm can still get to in the time
// it has left to retreat. Where an attack is reasonable (judge.hh), the turn
// attacks, from any range; with none it moves the worm, to cover or toward
// the next attack. Only where everything costs the team more than a worm is
// the turn skipped. With a clock, the budget is what the time left holds at
// the pace the thought goes; a thought that ran out of time before it judged
// anything judges the nearest shots and rough plans anyway, so a turn is
// never stood idle. Where the moment's luck is guessed (Moment::luck), or
// the hands miss, the finalists are judged over a few guesses of it.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::bot {

// The rehearsed frames a turn's thought takes at most: about 15 seconds on
// a desktop of 2025.
inline constexpr std::int64_t DEFAULT_THINK_FRAMES = 2'500'000;

// A thought's clock: how long it has before its turn's keys are due.
class ThinkClock {
public:
    ThinkClock() = default;
    ThinkClock(const ThinkClock&) = delete;
    ThinkClock& operator=(const ThinkClock&) = delete;
    ThinkClock(ThinkClock&&) = delete;
    ThinkClock& operator=(ThinkClock&&) = delete;
    virtual ~ThinkClock() = default;

    // The milliseconds left; 0 or less once they are up.
    [[nodiscard]] virtual std::int64_t ms_left() const = 0;
};

// The rehearsed frames a thought that ran out of time before it found a
// plan to play judges anyway, from the nearest flights and the rough plans:
// a turn begun a moment late rather than one stood idle.
inline constexpr std::int64_t RESCUE_FRAMES = 25'000;

struct ThinkOptions {
    std::int64_t most_frames = DEFAULT_THINK_FRAMES;
    // Set from another thread, the thought stops at its next plan.
    const std::atomic<bool>* stop = nullptr;
    // With a clock, each stage's frames are what the time left holds at the
    // pace the thought has rehearsed at so far, short of a reserve for the
    // rope's turns and the end; without one, most_frames alone.
    const ThinkClock* clock = nullptr;
    // What the turn is judged by (judge.hh). On Easy it is thought through
    // for a quarter of the frames, with no rope turns.
    Taste taste = {};
    // The best few plans may be weighed against the enemy's reply (reply_cost), within a REPLY_SHARE of the frames. Off by
    // default: in 70 matches against the same bot without it, it won 19 and
    // lost 49 with that share taken from the search, and 36 to 34 with it
    // given on top. The few direct shots it foresees are not the enemy's
    // whole arsenal, and do not pay for the frames.
    bool weigh_replies = false;
    // Rope turns built a move at a time (rope_turns) are tried too, after the rest of the search, with a ROPE_SHARE of the
    // frames on top of its own. Taken from the search instead, the share
    // cost the bot its best shot on many turns in the expert replays' weapon
    // fights; tried first, a thought stopped late lost the weapons' plans.
    bool rope = false;
    // Whether the worm climbs into the vehicles and mounted guns it can reach
    // (vehicle_plans.hh).
    bool vehicles = true;
    // Whether the hands miss as the difficulty's do (misses.hh): the plans
    // weighed at the end are each played with a few misses too, so the turn
    // chosen is a good one for such hands, and it plays with a miss of its
    // own. Its rehearsal, and what the thought says it leaves, are of the
    // turn as it plays, miss and all.
    bool misses = false;
    // The threads that rehearse plans at once. The plans are judged in the
    // same order however many there are, so with no clock the thought is
    // the same with one or many.
    std::size_t workers = 1;
    // Whether the hands take their time as a player does: the turn is
    // chosen as quick as the hands go, then played paced() if its rehearsal
    // ends the same. Off for the tools that measure the bot against replays.
    bool paced = false;
    // The rules the turn keeps to, besides the match's own: a plan whose
    // rehearsal breaks one is not chosen. With no attack that keeps them the
    // worm moves, takes a crate or skips its turn. With none asked for, the
    // thought is as it would be without them.
    RuleSet rules = {};
};

// A pause after an item is chosen, and before the fire key or the click
// that uses it, in frames: a player's pace.
inline constexpr std::int32_t PACE_CHOSEN = 35;
inline constexpr std::int32_t PACE_FIRE = 15;
// The mark a pause paced() adds carries in its Step::b: a player's pause,
// which tuning leaves alone.
inline constexpr std::int32_t PACE_PAUSE = 1;

// `plan` at a player's pace: PACE_CHOSEN after each item chosen and
// PACE_FIRE before each press of the fire key or the button, up to the
// plan's first KEYS step (a rope chain's moves keep their timing).
[[nodiscard]] Plan paced(const Plan& plan);

// The rope's turns get this share of a thought's frames, besides the frames
// the rest of the search has: one in this many.
inline constexpr std::int64_t ROPE_SHARE = 3;

// The share of a thought's frames the enemy's replies take: one in this many.
inline constexpr std::int64_t REPLY_SHARE = 3;
// A reply's cost counts this fraction of what it takes: the enemy finds it
// often, not always.
inline constexpr std::int64_t REPLY_DIVISOR = 2;

// The plan a turn plays, and what its rehearsal left as the next turn
// starts (or as the round ends): the teams' health and the match's checksum.
struct Thought {
    Plan plan;
    Weapon weapon = Weapon::NONE;
    std::int64_t value = 0;
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    std::size_t plans_tried = 0;
    std::int64_t frames = 0;
};

// Whether the arsenal planner ever plans with `weapon` as its turn's item:
// the weapons that hurt, not the tools, the utilities or Skip Go.
[[nodiscard]] bool attacks_with(Weapon weapon);

// The enemy's worst reply, from `at` as the enemy's turn starts, to the team
// `team`: what the health and worms its side lost cost it (OWN_POINT a point,
// OWN_KILLED a worm), the most of a few shots at the side's worm nearest the
// enemy's: the Bazooka and the Grenade over a spread of aims and powers, the
// Shotgun straight at it; those the enemy has, within `most_frames`.
[[nodiscard]] std::int64_t reply_cost(const Moment& at, std::uint32_t team, std::int64_t most_frames,
                                      std::int64_t* frames = nullptr);

// The turn of `turn`'s worm from `from`, thought through within `options`.
[[nodiscard]] Thought think(const Moment& from, Turn turn, const ThinkOptions& options = {});

}  // namespace wh::bot
