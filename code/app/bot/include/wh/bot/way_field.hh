// SPDX-License-Identifier: GPL-3.0-or-later
// How far a worm has to fly or swing round the land to one of some places,
// where the straight line would lead it into a wall; and how far it has to go
// where it may dig its way through the land too.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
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

// A pixel through land counts as this many in the open: a Blow Torch or a
// Drill goes about a hundred a turn, and a shell's hole is half of that.
inline constexpr std::int32_t LAND_PIXEL = 4;
// A pixel up with no slope underfoot counts as this many: only a rope, a Jet
// Pack or a Teleport takes a worm up a cliff.
inline constexpr std::int32_t CLIMB_PIXEL = 3;

// The way a worm goes or digs to a place, in two parts.
struct DugWay {
    std::int32_t open = 0;  // the pixels in the open, those up a cliff CLIMB_PIXEL times
    std::int32_t land = 0;  // the pixels through land
};

// The way from `from` to the nearest of `to` through the air and the land of
// `state`'s map, a pixel of land counting as LAND_PIXEL: over the top of the
// map and clear of the water. Land that nothing breaks is no way. None where
// there is no way at all, or nowhere to go.
[[nodiscard]] std::optional<DugWay> dug_way(const sim::MatchState& state, Place from, std::span<const Place> to);

}  // namespace wh::bot
