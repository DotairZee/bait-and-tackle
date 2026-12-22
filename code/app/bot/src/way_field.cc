// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/bot/way_field.hh>

#include <wh/bot/position.hh>

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <optional>
#include <queue>
#include <span>
#include <utility>
#include <vector>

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

// How far under a worm on its way land still bears it, in squares: a slope it
// walks up.
constexpr std::int32_t UNDERFOOT = 3;

// The least the way from a square to one so many columns and rows off is.
[[nodiscard]] constexpr std::int32_t least_way(std::int32_t across, std::int32_t down) {
    const std::int32_t corners = std::min(across, down);
    return (corners * ACROSS_CORNER) + ((std::max(across, down) - corners) * SQUARE);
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

std::optional<DugWay> dug_way(const sim::MatchState& state, Place from, std::span<const Place> to) {
    struct Square {
        std::int32_t column = 0;
        std::int32_t row = 0;
    };

    struct Node {
        std::int32_t way = NO_WAY;  // the way so far, land counted in full
        std::int32_t land = 0;      // the pixels of it through land
        std::int8_t is_open = -1;   // not looked at yet
        std::int8_t bears = -1;     // land underfoot: not looked at yet
    };

    // The nearest first by the way so far and the least that is left of it.
    struct Reached {
        std::int32_t whole = 0;
        std::int32_t way = 0;
        std::int32_t index = 0;

        auto operator<=>(const Reached&) const = default;
    };

    const std::int32_t columns = (state.landscape.mask.width + SQUARE - 1) / SQUARE;
    const std::int32_t rows = (state.landscape.mask.height + SKY + SQUARE - 1) / SQUARE;
    if (to.empty() || columns <= 0 || rows <= 0) {
        return std::nullopt;
    }

    // A worm off the map's side goes from its edge.
    const auto square_of = [columns, rows](Place place) {
        return Square{.column = std::clamp(column_of(place.x), 0, columns - 1),
                      .row = std::clamp(row_of(place.y), 0, rows - 1)};
    };
    std::vector<Square> ends;
    std::ranges::transform(to, std::back_inserter(ends), square_of);
    std::vector<Node> nodes(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    const auto node_at = [&nodes, columns](std::int32_t column, std::int32_t row) -> Node& {
        return nodes[(static_cast<std::size_t>(row) * static_cast<std::size_t>(columns)) +
                     static_cast<std::size_t>(column)];
    };
    const auto is_open = [&state, &node_at](std::int32_t column, std::int32_t row) {
        Node& node = node_at(column, row);
        if (node.is_open < 0) {
            node.is_open = open(state, column, row) ? 1 : 0;
        }

        return node.is_open == 1;
    };
    const auto bears = [&node_at, &is_open, rows](std::int32_t column, std::int32_t row) {
        Node& node = node_at(column, row);
        if (node.bears < 0) {
            node.bears = 0;
            for (std::int32_t under = row + 1; under <= std::min(row + UNDERFOOT, rows - 1); ++under) {
                node.bears = !is_open(column, under) ? 1 : node.bears;
            }
        }

        return node.bears == 1;
    };
    const auto left_from = [&ends](std::int32_t column, std::int32_t row) {
        std::int32_t least = NO_WAY;
        for (const Square end : ends) {
            least = std::min(least, least_way(std::abs(end.column - column), std::abs(end.row - row)));
        }

        return least;
    };

    std::priority_queue<Reached, std::vector<Reached>, std::greater<>> next;
    const Square start = square_of(from);
    // A worm stands on land: the squares about it are its place, open or not.
    const auto stands = [&node_at, columns, rows](Square at) {
        for (std::int32_t row = std::max(at.row - 1, 0); row <= std::min(at.row + 1, rows - 1); ++row) {
            for (std::int32_t column = std::max(at.column - 1, 0); column <= std::min(at.column + 1, columns - 1);
                 ++column) {
                node_at(column, row).is_open = 1;
            }
        }
    };
    stands(start);
    std::ranges::for_each(ends, stands);
    node_at(start.column, start.row).way = 0;
    next.push({.whole = left_from(start.column, start.row), .way = 0, .index = (start.row * columns) + start.column});
    while (!next.empty()) {
        const Reached here = next.top();
        next.pop();
        const std::int32_t column = here.index % columns;
        const std::int32_t row = here.index / columns;
        const Node node = node_at(column, row);
        if (here.way > node.way) {
            continue;
        }

        if (here.whole == here.way) {
            return DugWay{.open = here.way - (node.land * LAND_PIXEL), .land = node.land};
        }

        for (std::int32_t down = -1; down <= 1; ++down) {
            for (std::int32_t right = -1; right <= 1; ++right) {
                const std::int32_t to_column = column + right;
                const std::int32_t to_row = row + down;
                if ((down == 0 && right == 0) || to_column < 0 || to_column >= columns || to_row < 0 ||
                    to_row >= rows || (to_row * SQUARE) + (SQUARE / 2) - SKY >= state.data.frame.water_level) {
                    continue;
                }

                const std::int32_t step = down != 0 && right != 0 ? ACROSS_CORNER : SQUARE;
                const bool through_air = is_open(to_column, to_row);
                if (!through_air && state.landscape.indestructible) {
                    continue;
                }

                const bool climbs = through_air && down < 0 && !bears(column, row);
                const std::int32_t way = here.way + (step * (!through_air ? LAND_PIXEL : climbs ? CLIMB_PIXEL : 1));
                Node& other = node_at(to_column, to_row);
                if (way < other.way) {
                    other.way = way;
                    other.land = node.land + (through_air ? 0 : step);
                    next.push({.whole = way + left_from(to_column, to_row),
                               .way = way,
                               .index = (to_row * columns) + to_column});
                }
            }
        }
    }

    return std::nullopt;
}

}  // namespace wh::bot
