// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- the plans the bot tries for an item: for each way an item is
// used (aimed and charged, fired at once, set down, aimed with the cursor,
// flown, swung on and so on), the keys and the pointer's moves of each try.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace wh::bot {

// How an item is used, which picks its plans and how they are judged.
enum class Use : std::uint8_t {
    CHARGED,   // aimed, the fire key's hold its power
    HOMING,    // a target clicked, then aimed and charged
    SHOT,      // aimed, fired at once
    PLACED,    // set down beside the worm
    FLIER,     // the Super Sheep and the Aqua Sheep
    TARGETED,  // at a point picked with the cursor
    IN_PLACE,  // used where the worm stands
    MINE,
    BLOWTORCH,
    TELEPORT,
    GIRDER,  // and the Bridge Kit
    ROPE,
    JET_PACK,
    BUNGEE,
    PARACHUTE,
    // From a utility crate: taken with the Teleport, then used when the team
    // has it (the Damage x2, the Crate Spy, the Double Time, the Crate Shower).
    FROM_CRATE,
    DOUBLED,
};

// How `weapon` is used, by its aim style and how it fires.
[[nodiscard]] Use use_of(const sim::MatchState& state, Weapon weapon);

// A way and an aim to throw the rope at.
struct RopeAim {
    std::int32_t way = 0;
    std::int32_t degrees = 0;
};

// The rope thrown at `aim`, until it hangs the worm.
[[nodiscard]] std::vector<Step> rope_throw(RopeAim at);

// The aims the bot tries the rope at: both ways, from below level to nearly
// straight up.
[[nodiscard]] std::vector<RopeAim> rope_aims();

// The plans for `weapon`, used as `use`, from the match as it stands on
// `turn`; for the rope, from the aims it catches at (choice.hh's
// rope_catches).
[[nodiscard]] std::vector<Plan> plans_for(Weapon weapon, Use use, const sim::MatchState& state, Turn turn,
                                          std::span<const RopeAim> rope_catches);

// Fewer plans for `weapon` than plans_for() makes, for a match's turn, in
// which every item the team has is tried: the aimed ones every 15 degrees,
// at four powers, a thrown one on a fuse of three.
[[nodiscard]] std::vector<Plan> coarse_plans(Weapon weapon, Use use, const sim::MatchState& state, Turn turn);

// The walks a turn that only moves tries, each way, in frames; and how long
// a jump is given to land.
inline constexpr std::array MOVE_WALKS{40, 100, 200};
inline constexpr std::int32_t JUMP_LANDING = 60;

// The turns that only move `turn`'s worm: walks and jumps each way, each
// ended with Skip Go where the team has it, else by the turn's time.
[[nodiscard]] std::vector<Plan> move_plans(const sim::MatchState& state, Turn turn);

}  // namespace wh::bot
