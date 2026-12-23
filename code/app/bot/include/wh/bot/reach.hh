// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- where the turn's worm can get to: the places it can stand,
// found by moving copies of the match on from place to place as a player
// moves a worm: walks either way, jumps and backflips, and the rope, the Jet
// Pack, the Bungee and the Parachute where the team has them. Each place
// comes with the keys that take the worm there and the copy of the match
// with the worm standing there, from which a shot or another move is
// rehearsed as it would play. A way that hurts the worm or ends its turn
// leads nowhere.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace wh::bot {

// A walk is looked at every WALK_LOOK frames, for WALK_LOOKS of them at
// most, for a place to stand.
inline constexpr std::int32_t WALK_LOOK = 20;
inline constexpr std::int32_t WALK_LOOKS = 20;
// Two places in the same square of this many pixels are one: the first found
// is kept.
inline constexpr std::int32_t SPOT_SQUARE = 14;
// A worm this near an enemy worm, across and up or down, stands beside it,
// within reach of its fists: a place of its own, wherever a walk is looked
// at.
inline constexpr std::int32_t BESIDE_ACROSS = 18;
inline constexpr std::int32_t BESIDE_UP = 14;
// The places moved on from together, of those found last.
inline constexpr std::size_t REACH_ROUND = 12;
// The frames a worm is given to come to rest after a move.
inline constexpr std::int32_t REST_MOST = 250;

// A place the worm can stand.
struct Spot {
    Place at;
    std::vector<Step> steps;  // the keys that take it there, none for where it stood
    std::string words;
    std::int32_t frames = 0;  // the time they take
    std::int64_t cost = 0;    // what the counted items they use up are worth
    bool beside = false;      // beside an enemy worm (BESIDE_ACROSS)
    // The match with the worm there and the hands at rest.
    std::shared_ptr<const Rehearsal> copy;
};

struct ReachOptions {
    // The frames a way takes at most.
    std::int32_t longest = 0;
    // Whether the rope and the other ways to travel are tried, from where
    // the worm stands, or walks and jumps alone.
    bool travels = false;
    // Told the frames rehearsed so far: whether to stop there.
    std::function<bool(std::int64_t frames)> enough;
    std::size_t workers = 1;
    // The rules the turn keeps to, where the moment has a record
    // (Moment::record): a place whose way there breaks one is none. While
    // they ask for a crate, the places nearest one are moved on from first,
    // and a place reached with it taken is not the same as the place without.
    RuleSet rules = {};
    // Whether the worm looks for a vehicle or a mounted gun to climb into: the
    // places nearest each are among those moved on from.
    bool vehicles = false;
};

struct Reach {
    std::vector<Spot> spots;  // in the order found, where the worm stood first
    std::size_t tried = 0;    // the moves rehearsed
    std::int64_t frames = 0;
};

// The places `turn`'s worm can get to from `from`, within `options`: none
// where the worm does not come to rest in its own turn. The same whatever
// the number of workers while `enough` depends on the frames alone.
[[nodiscard]] Reach reach(const Moment& from, Turn turn, const ReachOptions& options);

}  // namespace wh::bot
