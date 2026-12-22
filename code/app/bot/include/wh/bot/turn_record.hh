// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot::TurnRecord -- what a worm did in its turn, as a rehearsal plays
// it: the crates it took and when, the shots it fired and how it stood at
// each, where its shots went, and where the worm went and ended. The health
// each team had as the turn began says what the turn cost each. What the
// rules players agree on for a scheme are kept or broken by (rules.hh).
#pragma once

#include <wh/bot/plan.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/messages/crate_collected.hh>
#include <wh/sim/messages/weapon_used.hh>
#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/crate_kind.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm_state.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace wh::bot {

// A crate the turn's worm took.
struct CrateTaken {
    sim::CrateKind kind = sim::CrateKind::NONE;
    std::int32_t frame = 0;  // of the turn, as TurnRecord::frames counts them
};

// A shot the turn's worm fired, or a use of an item.
struct ShotFired {
    Weapon weapon = Weapon::NONE;
    // How the worm stood as it fired: on the ground, or in NINJA_ROPE,
    // PARACHUTE, BUNGEE or JET_PACK.
    WormState from = WormState::IDLE;
    std::int32_t frame = 0;
    // The rest is of a shot that flies.
    // Its fuse, where the worm's fuse setting times it.
    std::optional<std::int32_t> fuse_ms = std::nullopt;
    bool full_bounce = false;  // the worm's bounce setting at its highest
    bool low_gravity = false;
    std::vector<Place> flight;  // where it was each frame, from the worm to where it went off
    // How far it was from the nearest enemy worm when last seen in flight.
    std::int32_t from_enemy = 0;
    // The longest it lay still at a stretch before it went off, in frames.
    std::int32_t rested = 0;
};

// What a step told of the turn's worm: a shot fired or a crate taken.
using TurnEvent = std::variant<sim::WeaponUsed, sim::CrateCollected>;

struct TurnRecord {
    Turn turn;
    std::int32_t frames = 0;  // the frames of the turn watched so far
    std::vector<std::int32_t> health;  // each team's as the turn began, the first team's first
    std::vector<CrateTaken> crates;
    std::vector<ShotFired> shots;
    // Where the worm stood as the turn began, where it is or was as its turn
    // ended, and the farthest left and right it was in between.
    Place start;
    Place end;
    std::int32_t leftmost = 0;
    std::int32_t rightmost = 0;
    // Which way from the middle of the map the team's own side lies, by where
    // its side's living worms stood as the turn began and where the others'
    // did: -1 left, 1 right, 0 with no other side left.
    std::int32_t own_way = 0;

    // The match after a frame: `from` is how the worm stood before it, and
    // `told` what its step told.
    void watch(const sim::MatchState& state, WormState from, std::span<const TurnEvent> told);

private:
    // A shot in flight: the object it is, and its place among `shots`.
    struct Flying {
        sim::ObjectId object = sim::NO_OBJECT;
        std::size_t shot = 0;
        math::Fixed x;
        math::Fixed y;
        std::int32_t rested = 0;
    };

    void follow(const sim::MatchState& state, std::size_t fired);

    std::vector<Flying> flying_;
    sim::ObjectId newest_ = sim::NO_OBJECT;  // the last object the match had made
};

// The record of `turn` as it begins in `state`, nothing done yet.
[[nodiscard]] TurnRecord record_of(const sim::MatchState& state, Turn turn);

// The health each team lost since `record`'s turn began, the first team's
// first; less than 0 for a team that has more.
[[nodiscard]] std::vector<std::int32_t> lost_since(const TurnRecord& record, const sim::MatchState& state);

}  // namespace wh::bot
