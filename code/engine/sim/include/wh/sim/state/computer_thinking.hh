// SPDX-License-Identifier: GPL-3.0-or-later
// Where a computer player's thinking stands between frames. WA.exe runs the
// thinking on a stack of its own and leaves it between slices, a slice a
// frame; here each function of the thinking that may pause is a frame of
// its own, which keeps the step it stopped at and its locals, so a match
// with a thinking computer copies as plain values.
#pragma once

#include <wh/sim/stage/object_id.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace wh::sim {

// The plan the computer carries out: 0x18 words whose meaning after the
// first seven depends on its kind (word 6, 1 to 5; 0 for none).
inline constexpr std::size_t COMPUTER_PLAN_WORDS = 0x18;
using ComputerPlan = std::array<std::int32_t, COMPUTER_PLAN_WORDS>;

// The thinking's loop: a step, then the slice ends.
struct ThinkLoopFrame {
    std::int32_t at = 0;
    std::int32_t result = 0;  // the last step's: 0 ends the thinking

    friend bool operator==(const ThinkLoopFrame&, const ThinkLoopFrame&) = default;
};

// One step: decide, then press the keys decided.
struct ThinkStepFrame {
    std::int32_t at = 0;

    friend bool operator==(const ThinkStepFrame&, const ThinkStepFrame&) = default;
};

// The decision: what it knows is refreshed, then its state's work runs.
struct DecideFrame {
    std::int32_t at = 0;  // where the PLAN state's work stands, 0 before it
    std::int32_t x = 0;   // its worm's place as the PLAN state's work began, 16.16
    std::int32_t y = 0;

    friend bool operator==(const DecideFrame&, const DecideFrame&) = default;
};

// The places to stand found from a point, into the spots (`route` 0) or
// the route (1); the worm's layers lose the crates' for the search.
struct FindSpotsFrame {
    std::int32_t at = 0;
    std::int32_t x = 0;  // 16.16
    std::int32_t y = 0;
    std::int32_t route = 0;
    std::uint32_t collides_with = 0;  // the worm's layers before the search

    friend bool operator==(const FindSpotsFrame&, const FindSpotsFrame&) = default;
};

// The path search from a point: the start's spot, then walks right and
// left. It gives the spots it found, 0 when it gave up.
struct PathSearchFrame {
    std::int32_t at = 0;
    std::int32_t x = 0;  // 16.16
    std::int32_t y = 0;
    std::int32_t cannot_walk = 0;
    std::int32_t penalty = 0;  // the start's

    friend bool operator==(const PathSearchFrame&, const PathSearchFrame&) = default;
};

// A place of the walk, and all it leads to; x and y move on with its step.
struct PathWalkFrame {
    std::int32_t at = 0;
    std::int32_t x = 0;  // 16.16
    std::int32_t y = 0;
    std::int32_t direction = 0;  // 1 right, -1 left
    std::int32_t penalty = 0;    // the most danger the walk may go into
    std::int32_t drop = 0;       // pixels to the ground below an edge
    std::int32_t jump = 0;       // the jumps tried from here

    friend bool operator==(const PathWalkFrame&, const PathWalkFrame&) = default;
};

// A jump's flight from a pixel, and the walks from where it lands.
struct PathJumpFrame {
    std::int32_t at = 0;
    std::int32_t x = 0;  // pixels
    std::int32_t y = 0;
    std::int32_t speed_x = 0;  // 16.16 a step
    std::int32_t speed_y = 0;
    std::int32_t direction = 0;
    std::int32_t penalty = 0;
    std::int32_t gravity = 0;  // as the jump began
    std::int32_t land_x = 0;   // 16.16
    std::int32_t land_y = 0;
    std::int32_t land_penalty = 0;

    friend bool operator==(const PathJumpFrame&, const PathJumpFrame&) = default;
};

// Where a weapon's search puts the plan it finds.
enum class PlanInto : std::int32_t {
    CANDIDATE = 0,  // the weapon list's candidate, weighed against the plan after
    PLAN = 1,       // the plan itself: the weapon the team already took this turn
};

// The shot search: the weapon lists, in WA.exe's order, into the plan.
struct ShotSearchFrame {
    std::int32_t at = 0;
    std::uint32_t random = 0;      // the computer's generator as the search began, kept with its plan
    std::int32_t bazooka_first = 0;

    friend bool operator==(const ShotSearchFrame&, const ShotSearchFrame&) = default;
};

// One of the search's weapon lists: the weapons the team can use, weighed
// by count and preference, up to four of them drawn and searched.
struct WeaponListFrame {
    std::int32_t at = 0;
    std::int32_t list = 0;      // which of the search's lists
    std::int32_t forced = 0;    // the one weapon of the worm's own list
    std::uint32_t random = 0;   // the search's
    std::int32_t tries = 0;

    friend bool operator==(const WeaponListFrame&, const WeaponListFrame&) = default;
};

// A weapon's own search, then its harm to its own side weighed.
struct WeaponSearchFrame {
    std::int32_t at = 0;
    std::int32_t weapon = 0;
    PlanInto into = PlanInto::CANDIDATE;

    friend bool operator==(const WeaponSearchFrame&, const WeaponSearchFrame&) = default;
};

// The search for a throw: from every few spots, at each enemy worm, for
// each fuse or flight time.
struct ThrowSearchFrame {
    std::int32_t at = 0;
    std::int32_t weapon = 0;
    PlanInto into = PlanInto::CANDIDATE;
    std::int32_t first_time = 0;   // 16.16 seconds
    std::int32_t last_time = 0;
    std::int32_t time_step = 0;
    std::int32_t fused = 0;        // the throw must land as its fuse runs out
    ObjectId worm = NO_OBJECT;
    std::int32_t found = 0;        // throws that made a plan
    std::int32_t ticks = 0;        // spots tried; it pauses before every other one
    std::int32_t radius = 0;
    std::int32_t damage = 0;
    std::int32_t pull_x = 0;       // the wind's and the gravity's pull a frame, 16.16
    std::int32_t pull_y = 0;
    std::int32_t lift = 0;         // added to an enemy's height to aim at
    std::int32_t fire = 0;         // the weapon's shot leaves fire
    std::int32_t target = 0;       // the enemy's slot in the world's list
    std::int32_t target_x = 0;
    std::int32_t target_y = 0;
    std::int32_t step = 0;         // spots between those tried
    std::int32_t spot = 0;

    friend bool operator==(const ThrowSearchFrame&, const ThrowSearchFrame&) = default;
};

// The search for a straight shot of a gun: every spot at each enemy worm in
// turn, pausing before each enemy.
struct LineSearchFrame {
    std::int32_t at = 0;
    std::int32_t weapon = 0;
    PlanInto into = PlanInto::CANDIDATE;
    ObjectId worm = NO_OBJECT;
    std::int32_t found = 0;   // shots that made a plan
    std::int32_t radius = 0;  // the blast counted where the shot stops
    std::int32_t damage = 0;
    std::int32_t target = 0;  // the enemy's slot in the world's list
    std::int32_t target_x = 0;
    std::int32_t target_y = 0;

    friend bool operator==(const LineSearchFrame&, const LineSearchFrame&) = default;
};

// The search for a close-combat blow: every spot, facing each way, once for
// each enemy worm, pausing before each.
struct CloseSearchFrame {
    std::int32_t at = 0;
    std::int32_t weapon = 0;
    PlanInto into = PlanInto::CANDIDATE;
    ObjectId worm = NO_OBJECT;
    std::int32_t found = 0;   // blows that would hurt an enemy
    std::int32_t damage = 0;
    std::int32_t top = 0;     // how far up the blow reaches, in pixels (negative)
    std::int32_t target = 0;  // the enemy's slot in the world's list

    friend bool operator==(const CloseSearchFrame&, const CloseSearchFrame&) = default;
};

// The search for a placed weapon: the best spot to set it down by an
// enemy, then the place on the route from there to run to.
struct PlacedSearchFrame {
    std::int32_t at = 0;
    std::int32_t weapon = 0;
    PlanInto into = PlanInto::CANDIDATE;
    ObjectId worm = NO_OBJECT;
    std::int32_t saved_x = 0;  // where the worm stood, 16.16
    std::int32_t saved_y = 0;

    friend bool operator==(const PlacedSearchFrame&, const PlacedSearchFrame&) = default;
};

// The search for a strike: the plane's run from the left, then from the
// right into `other`, the better kept. For each enemy it pauses, then tries
// every few of the spots from a random one.
struct StrikeSearchFrame {
    std::int32_t at = 0;
    std::int32_t weapon = 0;
    PlanInto into = PlanInto::CANDIDATE;
    ObjectId worm = NO_OBJECT;
    std::int32_t direction = 0;  // the way the plane flies: -1, then 1
    std::int32_t found = 0;      // drops that made a plan this run
    std::int32_t size = 0;       // the blast counted where the drops land
    std::int32_t damage = 0;
    std::int32_t slope = 0;      // how far across the wind takes a drop a pixel down, 16.16
    std::int32_t target = 0;     // the enemy's slot in the world's list
    std::int32_t target_x = 0;   // 16.16
    std::int32_t target_y = 0;
    std::int32_t first = 0;      // the first spot tried for this enemy
    ComputerPlan other{};        // the run from the right's plan

    friend bool operator==(const StrikeSearchFrame&, const StrikeSearchFrame&) = default;
};

// The search for a high place to teleport to: 50 random places, each
// dropped to the ground, a pause before each. Its answer is the run's.
struct HighPointFrame {
    std::int32_t at = 0;
    std::int32_t tries = 0;
    std::int32_t found = 0;
    std::int32_t best = 0;    // the best place's score
    std::int32_t worm_x = 0;  // its worm's place as the search began, 16.16
    std::int32_t worm_y = 0;

    friend bool operator==(const HighPointFrame&, const HighPointFrame&) = default;
};

using ThinkFrame =
    std::variant<ThinkLoopFrame, ThinkStepFrame, DecideFrame, FindSpotsFrame, PathSearchFrame, PathWalkFrame,
                 PathJumpFrame, ShotSearchFrame, WeaponListFrame, WeaponSearchFrame, ThrowSearchFrame, LineSearchFrame,
                 CloseSearchFrame, PlacedSearchFrame, StrikeSearchFrame, HighPointFrame>;

// A place on the search's path: pixels, and the move from it.
struct PathEntry {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t move = 0;

    friend bool operator==(const PathEntry&, const PathEntry&) = default;
};

// A place the search has been, in pixels.
struct PathPlace {
    std::int16_t x = 0;
    std::int16_t y = 0;

    friend bool operator==(const PathPlace&, const PathPlace&) = default;
};

inline constexpr std::int32_t PATH_DEPTH = 0x100;
inline constexpr std::int32_t PATH_PLACES = 0x1000;

// The path search's working state while it pauses. WA.exe keeps it in an
// object of the match's; each search sets it up again.
struct PathSearch {
    ObjectId worm = NO_OBJECT;
    std::int32_t route = 0;  // whether it fills the route, not the spots
    std::int32_t depth = 0;
    std::vector<PathEntry> path = std::vector<PathEntry>(PATH_DEPTH);
    std::int32_t visited_count = 0;
    std::vector<PathPlace> visited = std::vector<PathPlace>(PATH_PLACES);
    std::int32_t abort = 0;
    std::int32_t climb = 0;          // how far a step climbs or drops
    std::int32_t jump_trigger = 0;   // 8 when danger stopped the walk, 16 when a wall did
    std::int32_t unwound = 0;        // places given up since the walk stopped
    std::int32_t since_danger = 0;   // steps since the danger was last measured
    std::int32_t new_places = 0;     // a spot every 16
    std::int32_t write_at = 0;       // where the next spot's walk goes in the path
    std::int32_t spot_count = 0;
    std::int32_t countdown = 0;      // steps to the next pause
    std::int32_t deepest_drop = 0;   // pixels

    friend bool operator==(const PathSearch&, const PathSearch&) = default;
};

// The frames from the loop down to the one that paused, and what the last
// one to finish gave back to its caller.
struct ThinkStack {
    std::vector<ThinkFrame> frames;
    std::int32_t returned = 0;

    friend bool operator==(const ThinkStack&, const ThinkStack&) = default;
};

}  // namespace wh::sim
