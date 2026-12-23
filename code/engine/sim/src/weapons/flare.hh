// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's Flare (Worms Battle Islands), never in a WA match: it burns
// where it is set down for the rest of the turn and the four after it. When each
// of them ends a crate comes down near it, whatever the scheme's chance of one;
// one the scheme sends comes there too, in its stead.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>
#include <optional>

namespace wh::sim {

inline constexpr std::int32_t FLARE_TURNS = 4;
inline constexpr std::int32_t FLARE_REACH = 100;  // pixels to each side

// Where a crate comes in.
struct ComesIn {
    math::Fixed x;
    math::Fixed y;
};

// It has come to rest: it burns from the turn after this one on.
void light_flare(Projectile& projectile, MatchDelivery& delivery);

// Its frame. False once it has burnt out or sunk.
[[nodiscard]] bool flare_frame(Projectile& projectile, MatchDelivery& delivery);

// Where a crate meant to land at column `x` near height `y` comes in: from
// above an open map, or from the top of the free space there under a roof.
[[nodiscard]] ComesIn comes_in_at(const MatchState& match, std::int32_t x, std::int32_t y);

// Whether one burns.
[[nodiscard]] bool flare_burns(const MatchState& match);

// Where the turn's crate comes in for a burning flare, two match draws: over
// land in its reach, or over the flare itself with none there. None without a
// flare, and then nothing is drawn.
[[nodiscard]] std::optional<ComesIn> drop_by_flare(MatchState& match);

}  // namespace wh::sim
