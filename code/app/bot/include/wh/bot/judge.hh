// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- what a plan did, judged by the match it left: for a drill of one
// item, that the item was used and what it did; for a match, what the turn
// did to each side.
#pragma once

#include <wh/bot/item_plans.hh>
#include <wh/bot/lull.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wh::bot {

// What the match was before a plan, for judging what it became.
struct Before {
    std::vector<std::size_t> sides;  // each team's, as sides_of() gives them
    std::vector<std::int32_t> health;
    std::vector<std::int32_t> alive;        // each team's living worms
    std::vector<std::int32_t> worm_health;  // each worm's, as worm_healths() gives them
    std::uint32_t landscape = 0;
    std::size_t mines = 0;
    std::int32_t ammo = 0;
    std::vector<CrateId> crates;
    std::int32_t crates_taken = 0;  // as crates_taken() gives them
};

[[nodiscard]] Before before_of(const sim::MatchState& state, Weapon weapon);

// What a plan earns for using its item at all: the drill is of the item.
inline constexpr std::int64_t USED_VALUE = 300;
// A Bungee plan that hangs the worm on the line, worth more than any distance.
inline constexpr std::int64_t BUNGEE_HUNG = 5000;

// What a drill's plan did for `turn`'s team, as the next turn starts: ten for
// each point of health the enemy teams lost, less twenty for each of its own
// side's, USED_VALUE once the item is used; for the items that move the worm
// or leave something on the map, less a point for each pixel it ends from the
// nearest enemy worm; for a girder, 500 once it is placed; for a crate taken,
// 500, or 2000 for one holding the item.
[[nodiscard]] std::int64_t judge(Weapon weapon, Use use, const Before& before, const sim::MatchState& after, Turn turn);

// How lethal the bot's worms are each turn. Their hands miss as well, the
// harder the shot the more (misses.hh).
enum class Difficulty : std::uint8_t {
    // They go for damage, think a turn through for a quarter as long, and
    // miss often.
    EASY,
    // They go for damage, and miss a shot that is not easy now and then.
    MEDIUM,
    // They go for the kill: a worm killed counts for more, damage counts
    // for more the nearer it brings a worm to its death, and where the worm
    // ends counts for less. They miss only hard shots.
    HARD,
    // As Hard, and their hands never miss.
    EXPERT,
};

// Whether worms at `difficulty` go for the kill.
[[nodiscard]] constexpr bool lethal(Difficulty difficulty) { return difficulty >= Difficulty::HARD; }

// What a team's worms care about most, whatever its difficulty.
enum class Personality : std::uint8_t {
    BALANCED,
    // Damage above all: their own health and cover count for little.
    RECKLESS,
    // Their own health, their cover and crates count for more.
    TACTICAL,
    // The worm that hurt the team last, and its team, are the ones to hurt.
    VENGEFUL,
    // Knocking worms off the map: a worm killed with much of its health left
    // counts for the more, one pushed toward the water counts at every
    // difficulty, and plain damage for less.
    KNOCK_OFF_ARTIST,
};

// What a turn is judged by.
struct Taste {
    Difficulty difficulty = Difficulty::MEDIUM;
    Personality personality = Personality::BALANCED;
    // The worm a VENGEFUL team is after; team 0 for none.
    Turn grudge = {};
    // The team's turns that got nowhere up to now: its patience runs out with
    // them (PATIENCE_TURNS).
    Lull lull = {};
};

// What a turn of a match earns for `turn`'s team, as the next turn starts:
// ten for each point of health the enemy teams lost, less fifteen for each of
// its own side's; 400 for each enemy worm killed, less 600 for each of its own
// side's; 3000 once no enemy worm is left, less 3000 once none of its own side
// is; less SPENT_VALUE for using up one of `weapon`, an item the team has a
// count of;
// CRATE_VALUE for each crate of items taken; and where the turn's worm
// ends (position.hh): its cover once it has attacked, and otherwise its next
// shot too; and an attack that hurts no enemy costs WASTED_VALUE, so a turn
// spent moving beats a shot at nothing. On Hard and Expert, HARD_KILLED
// more for each enemy worm killed, FINISH_VALUE for each enemy worm in the
// share of its health it lost, and both as much against for the side's own
// worms; KNOCKED_POINT for each point of health an enemy worm killed had left;
// danger_value() for the enemy worms pushed toward the water; and after a turn
// that hurt the enemy, half the worth of where the worm ends, all but its way
// to the fight. In a Bait & Tackle match, hazard_value() of the black holes
// and sentry guns left on the land, and a Sentry Gun or Black Hole Grenade
// that leaves one threatening the enemy is no wasted attack.
inline constexpr std::int64_t SPENT_VALUE = 40;
// What each point of health the enemy teams lose earns, and each of their
// worms killed.
inline constexpr std::int64_t ENEMY_POINT = 10;
inline constexpr std::int64_t ENEMY_KILLED = 400;
// What each point of the team's own health, and each of its worms, lost
// costs it, and as much for a team allied with it: a side wins and loses as
// one, its allies' worms its own.
inline constexpr std::int64_t OWN_POINT = 15;
inline constexpr std::int64_t OWN_KILLED = 600;
inline constexpr std::int64_t WASTED_VALUE = 30;
// What a turn earns for each crate of items its worm takes. A health crate
// counts as the health it gives.
inline constexpr std::int64_t CRATE_VALUE = 200;
inline constexpr std::int64_t HARD_KILLED = 800;
inline constexpr std::int64_t FINISH_VALUE = 600;
// What Hard and Expert add for each point of health an enemy worm had left as
// the turn killed it: most for one knocked off the map unhurt.
inline constexpr std::int64_t KNOCKED_POINT = 10;

// With each turn of a lull from the second on, up to PATIENCE_TURNS of them, a
// turn that hurts nobody again counts its approach_value() half as much again,
// and earns PATIENCE_SHOT more where its worm ends with an enemy worm in clear
// sight: a tunnel toward the enemy, a hole blown in the land between or a
// Teleport to a place with a shot soon beats a walk to and fro. An attack then
// counts the shot it opened, as a turn that moves does. After one such turn
// alone none of this holds: a way opened is the enemy's too, and the enemy
// shoots first. In any lull, a worm that ends with no shot within STOOD_NEAR
// pixels of a place where one of the team's ended the lull's turns costs
// STOOD_VALUE.
inline constexpr std::int32_t PATIENCE_TURNS = 6;
inline constexpr std::int64_t PATIENCE_SHOT = 40;
inline constexpr std::int32_t STOOD_NEAR = 80;
inline constexpr std::int64_t STOOD_VALUE = 150;

// What a turn that hurt no enemy worm earns by the way its worm has to the
// fight as it ends: approach_value() and what a lull adds to it.
[[nodiscard]] std::int64_t way_value(const sim::MatchState& after, Turn turn, const Lull& lull);

// What a personality counts each side of a turn at, in hundredths of what a
// BALANCED team does.
struct Weights {
    std::int64_t damage = 100;    // the enemy worms' health
    std::int64_t own = 100;       // the team's own health and worms
    // The health and worms of the teams allied with it, whatever its
    // personality: a team is reckless with its own worms, not its ally's.
    std::int64_t allies = 100;
    std::int64_t standing = 100;  // where the turn's worm ends, but for its way to the fight
    std::int64_t crates = 100;
};

[[nodiscard]] Weights weights_of(Personality personality);
// What each point of health the worm a VENGEFUL team is after loses earns
// more, and each point the rest of its team loses.
inline constexpr std::int64_t GRUDGE_POINT = 15;
inline constexpr std::int64_t GRUDGE_TEAM_POINT = 5;
// What a KNOCK_OFF_ARTIST earns more for each point of health a worm it
// killed had left as the turn started, and how many times over an enemy
// worm's place near the water counts.
inline constexpr std::int64_t ARTIST_POINT = 12;
inline constexpr std::int64_t ARTIST_DANGER = 3;

// A reasonable attack: the enemy teams lost REASONABLE_DAMAGE health or more
// in all, and more than the team and its allies; but none that kills the last
// of the side's worms and leaves an enemy worm to win. `sides` is each team's,
// as sides_of() gives them. A turn with one attacks, from any range: a turn
// that only moves the worm, for cover or toward the fight, is played when no
// attack is reasonable.
inline constexpr std::int32_t REASONABLE_DAMAGE = 10;
[[nodiscard]] bool reasonable_attack(std::span<const std::int32_t> before, std::span<const std::int32_t> after,
                                     std::span<const std::size_t> sides, Turn turn);

// How near an attack's shots came to an enemy worm, as the search orders the
// attacks it tunes: NEAR_MISS_VALUE, less a point for each NEAR_MISS_PIXELS
// they stayed from the nearest, and nothing past that. A shot that missed by
// a little is tuned before one that missed by a lot, so a far shot is walked
// onto its target. Only the order of tuning: not the turn's value.
inline constexpr std::int64_t NEAR_MISS_VALUE = 100;
inline constexpr std::int32_t NEAR_MISS_PIXELS = 5;
[[nodiscard]] std::int64_t near_miss_value(std::int32_t closest);

[[nodiscard]] std::int64_t judge_turn(Weapon weapon, const Before& before, const sim::MatchState& after, Turn turn,
                                      const Taste& taste = {});

}  // namespace wh::bot
