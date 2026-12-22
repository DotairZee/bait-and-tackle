// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- how well a worm stands as its turn ends: whether the enemy's
// worms see it down a clear line, whether land covers it from above, how
// near the water it is, and how far it has wandered from the fight. Read off
// the landscape's collision mask, one bit a pixel.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/match.hh>
#include <wh/sim/state/bt_hazards.hh>

#include <cstdint>
#include <span>
#include <vector>

namespace wh::bot {

// An enemy worm nearer than this with a clear line to the worm can shoot it
// straight next turn.
inline constexpr std::int32_t EXPOSED_RANGE = 800;
// A clear line is a shot for both, and the enemy has the first: every enemy
// team plays before the worm does again, and with other worms alive in its
// team as many times as those. So a worm that a team is sure to shoot at before
// then costs EXPOSED_VALUE, what such worms lost more than those in cover, as
// judge_turn counts the turn's own health; with only some of the team's worms
// seeing it, their share of the turns it has until then.
inline constexpr std::int64_t EXPOSED_VALUE = 270;
// Its own shot, where it sees an enemy worm within EXPOSED_RANGE, is worth
// SETUP_VALUE when it is the next of its team to play, and as many times less
// as its team has worms living: a team down to its last worm goes where it has
// a shot, rather than wait in a pit turn after turn, and one with others keeps
// a worm that has none in cover.
inline constexpr std::int64_t SETUP_VALUE = 300;
// Land this far above the worm keeps off what falls: the strikes, a mortar,
// a grenade lobbed high.
inline constexpr std::int32_t ROOF_HEIGHT = 120;
inline constexpr std::int64_t ROOF_VALUE = 60;
// Nearer the water than this, each pixel costs WATER_POINT: a knock that
// would not hurt much drowns the worm.
inline constexpr std::int32_t WATER_MARGIN = 80;
inline constexpr std::int64_t WATER_POINT = 3;
// Farther than this from the nearest enemy worm, each APPROACH_PIXELS more
// cost a point: a worm out of reach can hurt no one next turn, so a turn
// with no shot worth taking goes toward the fight. Three hundred pixels
// nearer are worth about a third of an enemy worm's clear line on it,
// so the worm goes nearer by cover where it can. A worm still after a shot
// goes by the way it can go or dig (dug_way()), not the straight line: each
// pixel of land on it counts as LAND_PIXEL, and at any distance, so that one
// boxed off from every enemy worm digs, climbs or teleports out of there. To
// one that has attacked the land between is cover.
inline constexpr std::int32_t FAR_FROM_FIGHT = 450;
inline constexpr std::int32_t APPROACH_PIXELS = 3;
// On Hard, each enemy worm standing within DANGER_RANGE pixels above the
// water earns DANGER_POINT for each pixel nearer it: the best players knock
// worms off the map, and a worm pushed toward the water is one push from
// it. Pushed all the way it is worth thirty points of damage.
inline constexpr std::int32_t DANGER_RANGE = 150;
inline constexpr std::int64_t DANGER_POINT = 2;

// Bait & Tackle's weapons left on the land (sim::bt_hazards). A worm within
// an open black hole's reach at its next pull is as good as gone: one of the
// team's side costs HOLE_OWN_VALUE, as much as a worm of its own killed, and
// an enemy worm earns HOLE_ENEMY_VALUE, a little less than one killed. A
// worm that a gun of another side sees within its range takes a burst the
// next time it moves, up to 24 damage: one of the team's side costs
// SENTRY_OWN_VALUE, and an enemy worm that a gun of the team's side sees
// earns SENTRY_ENEMY_VALUE, as judge_turn counts that much health.
inline constexpr std::int64_t HOLE_OWN_VALUE = 600;
inline constexpr std::int64_t HOLE_ENEMY_VALUE = 350;
// A burst: three bullets of 8.
inline constexpr std::int64_t SENTRY_BURST_DAMAGE = 24;
inline constexpr std::int64_t SENTRY_OWN_VALUE = 15 * SENTRY_BURST_DAMAGE;
inline constexpr std::int64_t SENTRY_ENEMY_VALUE = 10 * SENTRY_BURST_DAMAGE;

// Whether the landscape is solid at `place`; outside the map, it is not.
[[nodiscard]] bool land_at(const sim::MatchState& state, Place place);

// Whether no land lies on the line from `from` to `to`, the few pixels
// around each end left out: a worm stands on land and touches it.
[[nodiscard]] bool clear_between(const sim::MatchState& state, Place from, Place to);

// How many living worms of each enemy team have a clear line to the worm of
// `turn` within EXPOSED_RANGE, the first team's first: none to a worm dead or
// gone.
[[nodiscard]] std::vector<std::int32_t> seen_by(const sim::MatchState& state, Turn turn);

// What the enemy worms that see the worm of `turn` cost it (EXPOSED_VALUE), as
// position_value() counts them; 0 for a worm dead or gone.
[[nodiscard]] std::int64_t exposure_value(const sim::MatchState& state, Turn turn);

// What a shot from where the worm of `turn` stands is worth (SETUP_VALUE), as
// position_value() counts it; 0 with no enemy worm in clear sight, and for a
// worm dead or gone.
[[nodiscard]] std::int64_t setup_value(const sim::MatchState& state, Turn turn);

// What being far from the fight costs the worm of `turn`, by the straight
// line: 0 within FAR_FROM_FIGHT of an enemy worm, or for a worm dead or gone.
[[nodiscard]] std::int64_t distance_value(const sim::MatchState& state, Turn turn);

// What the way to the fight costs the worm of `turn`: 0 within
// FAR_FROM_FIGHT of an enemy worm with no land in the way, or for a worm dead
// or gone.
[[nodiscard]] std::int64_t approach_value(const sim::MatchState& state, Turn turn);

// What the enemy worms of `team` standing near the water are worth (see
// DANGER_RANGE).
[[nodiscard]] std::int64_t danger_value(const sim::MatchState& state, std::uint32_t team);

// What `hazards` are worth to `team`, from where every living worm stands
// (see HOLE_OWN_VALUE).
[[nodiscard]] std::int64_t hazard_value(const sim::MatchState& state, std::span<const sim::BtHazard> hazards,
                                        std::uint32_t team);

// How well the worm of `turn` is covered: the enemy worms that see it, a
// roof, the water and distance_value(), without setup_value(). A
// worm that has attacked stands by this alone: the enemy's turn comes next,
// and a clear line helps only them. 0 for a worm dead or gone.
[[nodiscard]] std::int64_t cover_value(const sim::MatchState& state, Turn turn);

// cover_value() without distance_value(): what the place itself is worth.
[[nodiscard]] std::int64_t shelter_value(const sim::MatchState& state, Turn turn);

// How well the worm of `turn` stands for its next shot: shelter_value(),
// setup_value() and approach_value(): 0 for a worm no enemy sees, with no roof, out of the water's reach
// and near the fight. A worm dead or gone counts 0, its loss counted as health.
[[nodiscard]] std::int64_t position_value(const sim::MatchState& state, Turn turn);

}  // namespace wh::bot
