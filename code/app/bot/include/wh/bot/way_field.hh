// SPDX-License-Identifier: GPL-3.0-or-later
// How far a worm has to fly or swing round the land to one of some places,
// where the straight line would lead it into a wall.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace wh::bot {

// The way from a place with none, or with no places to go to.
inline constexpr std::int32_t NO_WAY = std::numeric_limits<std::int32_t>::max();

// The ways through the air of `state`'s map to the nearest of `to`, measured
// over squares of a few pixels a worm fits through: over the top of the map
// and clear of the water.
class WayField {
public:
    WayField(const sim::MatchState& state, std::span<const Place> to);

    // The pixels from `at` to the nearest of the places; NO_WAY for none.
    [[nodiscard]] std::int32_t from(Place at) const;

private:
    [[nodiscard]] bool inside(std::int32_t column, std::int32_t row) const {
        return column >= 0 && column < columns_ && row >= 0 && row < rows_;
    }

    [[nodiscard]] std::size_t index_of(std::int32_t column, std::int32_t row) const {
        return (static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_)) + static_cast<std::size_t>(column);
    }

    std::int32_t columns_ = 0;
    std::int32_t rows_ = 0;
    std::vector<std::int32_t> away_;  // each square's way, a row after a row
};

}  // namespace wh::bot
