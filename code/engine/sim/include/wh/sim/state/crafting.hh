// SPDX-License-Identifier: GPL-3.0-or-later
// Crafting, as Worms W.M.D has it: an alliance breaks weapons and utilities
// down for parts, and makes others from them. What the match was set up with
// (CraftingSetup) and what each alliance's bench holds as it plays
// (CraftingState). Off, both are empty and nothing reads them.
#pragma once

#include <wh/ids/weapon.hh>

#include <array>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

// The four parts, from the commonest to the rarest.
enum class CraftingPart : std::uint8_t {
    SCRAP,
    TAPE,
    FUSE,
    COG,
};

inline constexpr std::size_t CRAFTING_PARTS = 4;

// A count of each part, by CraftingPart.
using PartCounts = std::array<std::int32_t, CRAFTING_PARTS>;

// How many parts a match gives: at its start, and in its crates.
enum class PartSupply : std::uint8_t {
    NONE,
    FEW,
    SOME,
    LOTS,
};

inline constexpr std::size_t PART_SUPPLIES = 4;

// When a bench is used, and when what it gives comes.
enum class CraftingPace : std::uint8_t {
    // One weapon made or broken down a turn, as W.M.D has it: a weapon made
    // comes at the alliance's next turn, and there is nothing more to do with
    // the parts of one broken down until then.
    WAIT_A_TURN,
    // As often as the parts allow, a weapon made to be used at once and the
    // parts of one broken down to be spent at once.
    SAME_TURN,
};

inline constexpr std::size_t CRAFTING_PACES = 2;

// The orders a bench numbers before it starts again: a byte's worth.
inline constexpr std::int32_t ORDER_NUMBERS = 256;

// The match's setup for crafting, never changed once set up.
struct CraftingSetup {
    bool on = false;
    PartSupply starting_parts = PartSupply::SOME;
    PartSupply part_crates = PartSupply::SOME;
    CraftingPace pace = CraftingPace::WAIT_A_TURN;

    friend bool operator==(const CraftingSetup&, const CraftingSetup&) = default;
};

// One alliance's bench.
struct CraftingBench {
    PartCounts parts{};
    // The weapon being made, which the alliance has at its next turn; always
    // NONE in a match whose weapons come at once.
    ids::Weapon making = ids::Weapon::NONE;
    // Whether the bench was used since the alliance's last turn began, where
    // it makes or breaks down one weapon a turn; elsewhere always 0.
    std::int32_t used = 0;
    // The number the bench's next order bears, 0 to 255 and round again.
    std::int32_t next_order = 0;

    friend bool operator==(const CraftingBench&, const CraftingBench&) = default;
};

// What crafting keeps that changes as the match plays: each of up to
// `Alliances` alliances' bench.
template <std::size_t Alliances>
struct CraftingState {
    std::array<CraftingBench, Alliances> benches{};

    friend bool operator==(const CraftingState&, const CraftingState&) = default;
};

}  // namespace wh::sim
