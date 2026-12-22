// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- what the bot reads of a match as it stands: whose turn it is,
// the worms, their health and places, the crates, the mines, the items a team
// holds.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wh::bot {

// A team's worms at most.
inline constexpr std::uint32_t MOST_WORMS = 8;

// The turn's instant replay is asked for or plays: the match goes back to
// where the turn started and plays its log again, which is no new turn, and
// the hands let go.
[[nodiscard]] bool replay_due(const sim::MatchState& state);

// The worm whose turn the manager has; team 0 between turns.
[[nodiscard]] Turn turn_of(const sim::MatchState& state);

// The team whose turn it is, none while the instant replay is due or plays.
[[nodiscard]] std::uint32_t playing_team(const sim::MatchState& state);

// The manager has seen the round over: its end begins.
[[nodiscard]] bool round_over(const sim::MatchState& state);

// The worm of `team` in `slot` (both from 1) on the map, if it is there.
[[nodiscard]] const sim::Worm* worm_of(const sim::MatchState& state, std::uint32_t team, std::uint32_t slot);

[[nodiscard]] std::int32_t health_of(const sim::MatchState& state, std::uint32_t team, std::uint32_t slot);

[[nodiscard]] WormState state_of(const sim::MatchState& state, std::uint32_t team, std::uint32_t slot);

// The weapon in the hand of `team`.
[[nodiscard]] Weapon weapon_of(const sim::MatchState& state, std::uint32_t team);

// The side `team` plays on: teams allied are one side.
[[nodiscard]] std::size_t side_of(const sim::MatchState& state, std::uint32_t team);

// Whether `one` and `other` play on one side: allied, or the same team. Team 0
// is on no side.
[[nodiscard]] bool same_side(const sim::MatchState& state, std::uint32_t one, std::uint32_t other);

// Each team's side, by its number less one.
[[nodiscard]] std::vector<std::size_t> sides_of(const sim::MatchState& state);

// Where a worm is.
[[nodiscard]] Place place_of(const sim::Worm& worm);

// The living worms of the teams on another side than `team`.
[[nodiscard]] std::vector<Place> enemies(const sim::MatchState& state, std::uint32_t team);

[[nodiscard]] std::int32_t distance(Place one, Place other);

// How far `place` is from the nearest of `others`; far for none.
[[nodiscard]] std::int32_t nearest(Place place, std::span<const Place> others);

// How near the weapons in flight (the shots, the arrows) and the charges
// lit on the map come to the nearest of `targets`: the nearest of them;
// far, as nearest() says it, for none.
[[nodiscard]] std::int32_t nearest_shot(const sim::MatchState& state, std::span<const Place> targets);

// The crates on the map, or those holding `holding`.
[[nodiscard]] std::vector<Place> crates(const sim::MatchState& state, Weapon holding = Weapon::NONE);

// Each crate on the map, by its handle and where it was dropped: a crate
// that drops later is another.
struct CrateId {
    std::int32_t handle = 0;
    std::int32_t drop_x = 0;
    Weapon weapon = Weapon::NONE;  // NONE while what it holds is drawn as it is taken

    friend bool operator==(const CrateId&, const CrateId&) = default;
};

[[nodiscard]] std::vector<CrateId> crate_ids(const sim::MatchState& state);

// The count of `weapon` the alliances have, the infinite ones left out.
[[nodiscard]] std::int32_t ammo_of(const sim::MatchState& state, Weapon weapon);

// The crates of items the worms have taken, of every team: weapon and
// utility crates and those a team's last worm left, not health crates.
[[nodiscard]] std::int32_t crates_taken(const sim::MatchState& state);

// The health each team has, the first team's first.
[[nodiscard]] std::vector<std::int32_t> healths(const sim::MatchState& state);

// The health of each worm, MOST_WORMS to a team, the first team's first:
// none for a slot without a worm or a worm that is dead.
[[nodiscard]] std::vector<std::int32_t> worm_healths(const sim::MatchState& state);

// The living worms each team has, the first team's first.
[[nodiscard]] std::vector<std::int32_t> alive_worms(const sim::MatchState& state);

// The mines on the map.
[[nodiscard]] std::vector<Place> mines(const sim::MatchState& state);

// The group of function keys `weapon` is in, from its definition in the
// match: Bait & Tackle's kinds in the groups of the weapons they grew from.
[[nodiscard]] std::int32_t hotkey_group(const sim::MatchState& state, Weapon weapon);

// Whether `team` can choose `weapon` now: with its group's key, or from the
// weapon panel for an item no key cycles to.
[[nodiscard]] bool can_choose(const sim::MatchState& state, std::uint32_t team, Weapon weapon);

}  // namespace wh::bot
