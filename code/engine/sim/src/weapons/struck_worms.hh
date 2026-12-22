// SPDX-License-Identifier: GPL-3.0-or-later
// The worms a Bait & Tackle shot has struck, so that it strikes none of them
// again: a bit for each worm a match may have, in words of the shot's own block
// that are in the checksum and that nothing else it does goes by.
#pragma once

#include <wh/ids/teams.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

namespace wh::sim {

using Struck = std::array<std::int32_t*, 3>;
inline constexpr std::size_t WORMS_A_WORD = 32;
static_assert(ids::MOST_WORMS <= std::tuple_size_v<Struck> * WORMS_A_WORD);

// Those it has struck, and for a shot that strikes a worm twice at most, those
// it has struck twice.
[[nodiscard]] inline Struck struck_once(ProjectileBlock& block) {
    return {&block.homing_speed_x, &block.homing_speed_y, &block.jump_sound_frame};
}

[[nodiscard]] inline Struck struck_twice(ProjectileBlock& block) {
    return {&block.surfaced, &block.unknown_3, &block.double_times_taken};
}

inline void forget_struck(const Struck& struck) {
    for (std::int32_t* const word : struck) {
        *word = 0;
    }
}

[[nodiscard]] inline bool has_struck(const Struck& struck, const WormBlock& worm) {
    const std::size_t place = ((worm.team - 1) * ids::TEAM_WORMS) + (worm.slot - 1);
    const auto word = static_cast<std::uint32_t>(*struck.at(place / WORMS_A_WORD));
    return (word >> (place % WORMS_A_WORD) & 1U) != 0;
}

inline void note_struck(const Struck& struck, const WormBlock& worm) {
    const std::size_t place = ((worm.team - 1) * ids::TEAM_WORMS) + (worm.slot - 1);
    std::int32_t& word = *struck.at(place / WORMS_A_WORD);
    word = static_cast<std::int32_t>(static_cast<std::uint32_t>(word) | 1U << (place % WORMS_A_WORD));
}

}  // namespace wh::sim
