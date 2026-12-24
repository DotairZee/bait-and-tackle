// SPDX-License-Identifier: GPL-3.0-or-later
// A team's order to its alliance's bench: make a weapon from parts, or break
// one down for them. It is a match command as the keys' are, but one a team
// may give at any time, its turn or not.
#pragma once

#include <wh/sim/messages/message.hh>
#include <wh/sim/messages/payload.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_def.hh>

#include <cstdint>

namespace wh::sim {

enum class CraftAction : std::int32_t {
    MAKE = 0,
    BREAK_DOWN = 1,
};

struct CraftOrder {
    static constexpr MessageId ID = MessageId::CRAFT_ORDER;
    std::int32_t team = 0;                    // [0] 1..
    CraftAction action = CraftAction::MAKE;  // [1]
    Weapon weapon = Weapon::NONE;             // [2]
    // [3] the bench's number for it (CraftingBench::next_order), so an order
    // that comes twice, or late, is taken once
    std::int32_t number = 0;
    friend bool operator==(const CraftOrder&, const CraftOrder&) = default;
};

static_assert(WordLayout<CraftOrder> && MessageType<CraftOrder>);

// What stands in an order's way.
enum class CraftRefusal : std::uint8_t {
    NONE,        // nothing: the bench takes it
    OFF,         // the match has no crafting, or no such team still in it
    NO_RECIPE,   // the weapon is never made, or this match can't use it
    BENCH_USED,  // the alliance used its bench since its last turn began
    TOO_FEW_PARTS,
    ENDLESS,      // it has all of them it could want, and none to spare
    NONE_LEFT,    // none to break down
    ORDER_WAITS,  // the bench hasn't taken its last order yet: never the match's
                  // own answer, but the engine's that keeps the order
};

// Whatever the order's number.
[[nodiscard]] CraftRefusal craft_refusal(const MatchState& match, const CraftOrder& order);

// A team's alliance's bench; none for a team outside the match.
[[nodiscard]] const CraftingBench* bench_of(const MatchState& match, std::int32_t team);

// Whether the match could ever use `weapon`, so its bench makes it: it has a
// recipe, and the map has room for it (the strikes need an open sky).
[[nodiscard]] bool craftable(const MatchState& match, Weapon weapon);

}  // namespace wh::sim
