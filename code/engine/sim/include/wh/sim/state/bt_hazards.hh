// SPDX-License-Identifier: GPL-3.0-or-later
// What of Bait & Tackle's weapons stays on the land and threatens worms in
// later turns, read off a match for whoever weighs where a worm should stand:
// the open black holes, which swallow what their pull reaches, and the
// sentry guns standing guard, which shoot an enemy worm that moves within
// their range. None in a WA match.
#pragma once

#include <wh/sim/state/match_state.hh>

#include <cstdint>
#include <vector>

namespace wh::sim {

enum class BtHazardKind : std::uint8_t {
    BLACK_HOLE,
    SENTRY_GUN,
};

struct BtHazard {
    BtHazardKind kind = BtHazardKind::BLACK_HOLE;
    // Its middle, in pixels.
    std::int32_t x = 0;
    std::int32_t y = 0;
    // How far it reaches, in pixels: a black hole's pull at its next turn,
    // a gun's range.
    std::int32_t reach = 0;
    // The team that set down a gun, 0 for one the land started with; 0 for
    // a black hole, which takes any worm.
    std::uint32_t team = 0;

    friend bool operator==(const BtHazard&, const BtHazard&) = default;
};

// The black holes still open and the guns still guarding, in the order of
// the match's objects.
[[nodiscard]] std::vector<BtHazard> bt_hazards(const MatchState& match);

}  // namespace wh::sim
