// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/bot/way_field.hh>

#include <wh/bot/position.hh>

#include <algorithm>
#include <array>
#include <functional>
#include <queue>
#include <utility>

namespace wh::bot {

namespace {

// The squares' side, and how much sky over the map's top is counted.
constexpr std::int32_t SQUARE = 8;
constexpr std::int32_t SKY = 160;
// A worm fits through a square with no land this far from its middle, up,
// down and to the sides.
constexpr std::int32_t FITS = 5;
// The way from a square to the next, and to the one across its corner.
constexpr std::int32_t ACROSS_CORNER = 11;
// A place on or in the land is as far as the nearest open square within this
// many of its own.
constexpr std::int32_t NEAR_SQUARES = 2;

// Rounded down, so that a place off the map's left side is off the squares'.
[[nodiscard]] constexpr std::int32_t column_of(std::int32_t x) { return x < 0 ? ((x + 1) / SQUARE) - 1 : x / SQUARE; }

[[nodiscard]] constexpr std::int32_t row_of(std::int32_t y) { return y + SKY < 0 ? 0 : (y + SKY) / SQUARE; }

[[nodiscard]] bool open(const sim::MatchState& state, std::int32_t column, std::int32_t row) {
    const Place middle{.x = (column * SQUARE) + (SQUARE / 2), .y = (row * SQUARE) + (SQUARE / 2) - SKY};
    constexpr std::array<Place, 5> LOOKS{Place{.x = 0, .y = 0}, Place{.x = -FITS, .y = 0}, Place{.x = FITS, .y = 0},
                                         Place{.x = 0, .y = -FITS}, Place{.x = 0, .y = FITS}};
    return middle.y < state.data.frame.water_level &&
           std::ranges::none_of(
               LOOKS, [&](Place look) { return land_at(state, {.x = middle.x + look.x, .y = middle.y + look.y}); });
}

}  // namespace

WayField::WayField(const sim::MatchState& state, std::span<const Place> to)
    : columns_((state.landscape.mask.width + SQUARE - 1) / SQUARE)
    , rows_((state.landscape.mask.height + SKY + SQUARE - 1) / SQUARE)
    , away_(static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_), NO_WAY) {
    using Reached = std::pair<std::int32_t, std::pair<std::int32_t, std::int32_t>>;
    std::priority_queue<Reached, std::vector<Reached>, std::greater<>> next;
    const auto reach = [this, &next](std::int32_t column, std::int32_t row, std::int32_t away) {
        std::int32_t& known = away_[index_of(column, row)];
        if (away < known) {
            known = away;
            next.push({away, {column, row}});
        }
    };
    // A crate or a worm stands on land: the squares about it are its place,
    // open or not.
    for (const Place place : to) {
        for (std::int32_t down = -1; down <= 1; ++down) {
            for (std::int32_t right = -1; right <= 1; ++right) {
                if (inside(column_of(place.x) + right, row_of(place.y) + down)) {
                    reach(column_of(place.x) + right, row_of(place.y) + down, 0);
                }
            }
        }
    }

    while (!next.empty()) {
        const auto [away, square] = next.top();
        next.pop();
        const auto [column, row] = square;
        if (away > away_[index_of(column, row)]) {
            continue;
        }

        for (std::int32_t down = -1; down <= 1; ++down) {
            for (std::int32_t right = -1; right <= 1; ++right) {
                if (inside(column + right, row + down) && open(state, column + right, row + down)) {
                    reach(column + right, row + down, away + (down != 0 && right != 0 ? ACROSS_CORNER : SQUARE));
                }
            }
        }
    }
}

std::int32_t WayField::from(Place at) const {
    const std::int32_t column = column_of(at.x);
    const std::int32_t row = row_of(at.y);
    for (std::int32_t around = 0; around <= NEAR_SQUARES; ++around) {
        std::int32_t least = NO_WAY;
        for (std::int32_t down = -around; down <= around; ++down) {
            for (std::int32_t right = -around; right <= around; ++right) {
                if (inside(column + right, row + down)) {
                    least = std::min(least, away_[index_of(column + right, row + down)]);
                }
            }
        }

        if (least != NO_WAY) {
            return least + (around * SQUARE);
        }
    }

    return NO_WAY;
}

}  // namespace wh::bot
