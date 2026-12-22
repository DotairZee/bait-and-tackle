// SPDX-License-Identifier: GPL-3.0-or-later
// The outlines of a landscape's shape: WA.exe's presets scaled to the map,
// and shapes of our own, laid out from the seed.
#include <landgen/landscape_paths.hh>

#include <landgen/outline.hh>

#include <wh/assets/landgen/random_terrain.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace wh::assets::landgen {

namespace {

constexpr std::int32_t ONE = 0x10000;
constexpr std::int32_t HUNDRED = 100;
constexpr std::int32_t PRESETS = 4;
// An island's tunnels keep to its lower part, in percent of the map down.
constexpr std::int32_t ISLAND_TUNNELS_FROM = 38;

Point at(std::int32_t x, std::int32_t y) { return {x * ONE, y * ONE}; }

// The layout's own random numbers, apart from the generator's, whose state
// the outline's roughness starts from.
class Rolls {
public:
    explicit Rolls(std::uint32_t seed) : state_(seed) {
        // Neighbouring seeds part before the first number is used.
        for (int step = 0; step < 4; ++step) {
            advance();
        }
    }

    // least to most, both included.
    std::int32_t between(std::int32_t least, std::int32_t most) {
        advance();
        const auto range = static_cast<std::uint32_t>(most - least + 1);
        return least + static_cast<std::int32_t>((state_ >> 16) % range);
    }

private:
    void advance() { state_ = state_ * 1'664'525U + 1'013'904'223U; }

    std::uint32_t state_;
};

std::int32_t percent_of(std::int32_t whole, std::int32_t percent) { return whole * percent / HUNDRED; }

OutlinePath preset(LandscapeShape shape, std::int32_t width, std::int32_t height) {
    const bool cavern = cavern_shape(shape);
    const std::span<const Point> points = preset_outline(cavern, std::to_underlying(shape) % PRESETS);
    const auto scaled = [](std::int32_t value, std::int32_t to, std::int32_t from) {
        return static_cast<std::int32_t>(std::int64_t{value} * to / from);
    };
    OutlinePath path{.points = {}, .closed = cavern};
    for (const Point point : points) {
        path.points.push_back(
            {scaled(point.x, width, RANDOM_TERRAIN_WIDTH), scaled(point.y, height, RANDOM_TERRAIN_HEIGHT)});
    }

    return path;
}

// An island in the air: round, flatter above than below.
OutlinePath floating_island(std::int32_t x, std::int32_t y, std::int32_t half_width, std::int32_t half_height) {
    struct Corner {
        std::int32_t across;
        std::int32_t down;
    };

    // Percent of the half width and of the half height from the middle.
    constexpr std::array<Corner, 8> CORNERS{{{.across = -100, .down = -30},
                                             {.across = -65, .down = -100},
                                             {.across = 0, .down = -90},
                                             {.across = 65, .down = -100},
                                             {.across = 100, .down = -30},
                                             {.across = 60, .down = 60},
                                             {.across = 0, .down = 130},
                                             {.across = -60, .down = 60}}};
    OutlinePath path{.points = {}, .closed = true};
    for (const Corner corner : CORNERS) {
        path.points.push_back(at(x + percent_of(half_width, corner.across), y + percent_of(half_height, corner.down)));
    }

    return path;
}

// Tunnels through the land of a map tall enough for them, in rows from the
// water up, each open at one side of the land and closed in its middle. A
// tall land has far more earth than surface: they give its worms ground.
constexpr std::int32_t TUNNEL_ROOM = 235;

void add_tunnels(std::vector<OutlinePath>& tunnels, Rolls& rolls, std::int32_t width, std::int32_t height,
                 std::int32_t highest) {
    constexpr std::int32_t LEAST_HEIGHT = 900;
    constexpr std::int32_t FLOOR = 55;  // the lowest tunnel's floor, above the water
    constexpr std::int32_t STRETCH = 210;
    if (height < LEAST_HEIGHT) {
        return;
    }

    bool from_left = rolls.between(0, 1) == 0;
    for (std::int32_t floor = height - FLOOR; floor - TUNNEL_ROOM / 2 > highest; floor -= TUNNEL_ROOM) {
        const std::int32_t length = percent_of(width, rolls.between(50, 68));
        const std::int32_t count = length / STRETCH;
        const auto across = [&](std::int32_t step) {
            const std::int32_t in = length * step / count;
            return from_left ? in : width - in;
        };
        OutlinePath tunnel{.points = {}, .closed = true};
        // Along the roof inwards, then along the floor back out.
        for (std::int32_t step = 0; step <= count; ++step) {
            tunnel.points.push_back(at(across(step), floor - rolls.between(92, 135)));
        }

        for (std::int32_t step = count; step >= 0; --step) {
            tunnel.points.push_back(at(across(step), floor - rolls.between(0, 24)));
        }

        tunnels.push_back(std::move(tunnel));
        from_left = !from_left;
    }
}

struct SkyRows {
    std::int32_t top;
    std::int32_t bottom;
    // The room each island has; it never leaves it.
    std::int32_t wide;
    std::int32_t high;
};

// Rows of islands in the air between two heights, about one place in
// `missing` left empty.
void add_sky_islands(std::vector<OutlinePath>& paths, Rolls& rolls, std::int32_t width, const SkyRows& rows,
                     std::int32_t missing) {
    const std::int32_t count = (rows.bottom - rows.top) / rows.high;
    const std::int32_t columns = width / rows.wide;
    const std::int32_t wide = width / columns;
    for (std::int32_t row = 0; row < count; ++row) {
        const std::int32_t high = (rows.bottom - rows.top) / count;
        // Every other row stands half a place further on, one place shorter.
        const std::int32_t shift = (row % 2) * wide / 2;
        for (std::int32_t column = 0; column < columns - row % 2; ++column) {
            if (rolls.between(1, missing) == 1) {
                continue;
            }

            const std::int32_t half_width = percent_of(wide, rolls.between(24, 36));
            const std::int32_t half_height = percent_of(high, rolls.between(12, 21));
            const std::int32_t loose_x = wide / 2 - half_width - percent_of(wide, 6);
            const std::int32_t loose_y = high / 2 - half_height * 13 / 10 - percent_of(high, 8);
            paths.push_back(floating_island(shift + column * wide + wide / 2 + rolls.between(-loose_x, loose_x),
                                            rows.top + row * high + high / 2 + rolls.between(-loose_y, loose_y),
                                            half_width, half_height));
        }
    }
}

LandscapePaths many_islands(std::int32_t width, std::int32_t height, Rolls& rolls) {
    constexpr std::int32_t ISLAND_ROOM = 430;
    constexpr std::int32_t MOST_GROUND = 640;  // how high the islands in the water reach
    constexpr SkyRows SKY{.top = 90, .bottom = 0, .wide = 480, .high = 270};
    LandscapePaths made;
    OutlinePath ground;
    const std::int32_t reach = std::min(percent_of(height, 85), MOST_GROUND);
    const std::int32_t count = std::max(2, width / ISLAND_ROOM + rolls.between(0, 1));
    const std::int32_t room = width / count;
    for (std::int32_t island = 0; island < count; ++island) {
        const std::int32_t half = percent_of(room, rolls.between(30, 41));
        const std::int32_t loose = room / 2 - half - percent_of(room, 7);
        const std::int32_t middle = island * room + room / 2 + rolls.between(-loose, loose);
        const std::int32_t top = height - percent_of(reach, rolls.between(45, 95));
        const std::int32_t slope = rolls.between(-40, 40);
        const std::int32_t shoulder = half / 3;
        ground.points.insert(ground.points.end(),
                             {at(middle - half, height), at(middle - half + shoulder, top + slope),
                              at(middle + half - shoulder, top - slope), at(middle + half, height)});
    }

    made.paths.push_back(std::move(ground));
    SkyRows sky = SKY;
    sky.bottom = height - reach - 20;
    add_sky_islands(made.paths, rolls, width, sky, 5);
    return made;
}

LandscapePaths sky_islands(std::int32_t width, std::int32_t height, Rolls& rolls) {
    LandscapePaths made;
    add_sky_islands(made.paths, rolls, width, SkyRows{.top = 60, .bottom = height - 40, .wide = 380, .high = 195}, 9);
    made.roughness = 70;
    return made;
}

// A corner the curve keeps: it rounds only between points apart.
void add_corner(std::vector<Point>& points, std::int32_t x, std::int32_t y) {
    points.insert(points.end(), 3, at(x, y));
}

// A wall's top from `left` to `right`, with merlons standing on it.
void add_battlement(std::vector<Point>& points, std::int32_t left, std::int32_t right, std::int32_t top) {
    constexpr std::int32_t MERLON = 40;
    constexpr std::int32_t MERLON_HIGH = 26;
    // A merlon at each end, and one after every gap.
    const std::int32_t gaps = std::max(1, ((right - left) / MERLON - 1) / 2);
    const std::int32_t steps = 2 * gaps + 1;
    for (std::int32_t step = 0; step < steps; ++step) {
        const std::int32_t row = step % 2 == 0 ? top - MERLON_HIGH : top;
        add_corner(points, left + (right - left) * step / steps, row);
        add_corner(points, left + (right - left) * (step + 1) / steps, row);
    }
}

// The left fort, its front to the right: a tower at its back and one at its
// front, a lower wall between them, and galleries open to the front.
LandscapePaths forts(std::int32_t width, std::int32_t height, Rolls& rolls) {
    constexpr std::int32_t MOST_WIDE = 1500;
    constexpr std::int32_t MOST_HIGH = 1400;
    constexpr std::int32_t GALLERY = 88;
    constexpr std::int32_t FLOOR = 56;
    LandscapePaths made;
    made.mirrored = true;
    made.roughness = 0;
    const std::int32_t front = percent_of(width, 39);
    const std::int32_t back = front - std::min(percent_of(width, 34), MOST_WIDE);
    const std::int32_t high = std::min(percent_of(height, 82), MOST_HIGH);
    const std::int32_t tower = std::max(110, percent_of(front - back, rolls.between(20, 27)));
    const std::int32_t back_top = height - percent_of(high, rolls.between(82, 100));
    const std::int32_t front_top = height - percent_of(high, rolls.between(70, 92));
    const std::int32_t wall_top = height - percent_of(high, rolls.between(52, 64));

    OutlinePath fort;
    std::vector<Point>& points = fort.points;
    add_corner(points, back, height);
    add_battlement(points, back, back + tower, back_top);
    add_battlement(points, back + tower, front - tower, wall_top);
    add_battlement(points, front - tower, front, front_top);
    for (std::int32_t floor = wall_top + FLOOR; floor + GALLERY + FLOOR <= height; floor += GALLERY + FLOOR) {
        const std::int32_t deep = back + tower / 2 + percent_of(front - back, rolls.between(0, 25));
        add_corner(points, front, floor);
        add_corner(points, deep, floor);
        add_corner(points, deep, floor + GALLERY);
        add_corner(points, front, floor + GALLERY);
    }

    add_corner(points, front, height);
    made.paths.push_back(std::move(fort));
    return made;
}

LandscapePaths towers(std::int32_t width, std::int32_t height, Rolls& rolls) {
    constexpr std::int32_t ROOM = 215;
    constexpr std::int32_t LEAN = 10;
    LandscapePaths made;
    made.roughness = 25;
    OutlinePath skyline;
    const std::int32_t count = width / ROOM;
    const std::int32_t room = width / count;
    for (std::int32_t tower = 0; tower < count; ++tower) {
        const std::int32_t half = percent_of(room, rolls.between(26, 38));
        const std::int32_t middle = tower * room + room / 2;
        const std::int32_t top = height - percent_of(height, rolls.between(25, 86));
        add_corner(skyline.points, middle - half - LEAN, height);
        add_corner(skyline.points, middle - half, top);
        add_corner(skyline.points, middle + half, top);
        add_corner(skyline.points, middle + half + LEAN, height);
    }

    made.paths.push_back(std::move(skyline));
    return made;
}

// A long level island in the air: `middle` and `half` across, `top` down.
OutlinePath shelf(Rolls& rolls, std::int32_t middle, std::int32_t half, std::int32_t top) {
    constexpr std::int32_t STRETCH = 170;
    constexpr std::int32_t THICK = 62;
    const std::int32_t count = std::max(2, 2 * half / STRETCH);
    OutlinePath made{.points = {}, .closed = true};
    for (std::int32_t step = 0; step <= count; ++step) {
        made.points.push_back(at(middle - half + 2 * half * step / count, top + rolls.between(-9, 9)));
    }

    for (std::int32_t step = count - 1; step > 0; --step) {
        made.points.push_back(at(middle - half + 2 * half * step / count, top + THICK + rolls.between(0, 30)));
    }

    return made;
}

LandscapePaths flat(std::int32_t width, std::int32_t height, Rolls& rolls) {
    constexpr std::int32_t STRETCH = 170;
    constexpr std::int32_t SHELF_ROOM = 255;  // between the ground and the shelves over it
    constexpr std::int32_t SHELF_WIDE = 1250;
    constexpr std::int32_t MOST_SHELF_ROWS = 3;
    constexpr std::int32_t HEADROOM = 230;
    constexpr std::int32_t MOST_GROUND = 300;
    LandscapePaths made;
    made.roughness = 15;
    const std::int32_t edge = percent_of(width, 6);
    const std::int32_t top = height - std::min(percent_of(height, 34), MOST_GROUND);
    OutlinePath plain;
    plain.points.push_back(at(edge, height));
    const std::int32_t count = (width - 3 * edge) / STRETCH;
    for (std::int32_t step = 0; step <= count; ++step) {
        plain.points.push_back(at(edge + edge / 2 + (width - 3 * edge) * step / count, top + rolls.between(-14, 14)));
    }

    plain.points.push_back(at(width - edge, height));
    made.paths.push_back(std::move(plain));
    // A tall map has level shelves over the ground, row over row.
    for (std::int32_t up = 1; up <= MOST_SHELF_ROWS && top - up * SHELF_ROOM > HEADROOM; ++up) {
        const std::int32_t row = top - up * SHELF_ROOM;
        const std::int32_t shelves = std::max(1, width / SHELF_WIDE);
        const std::int32_t room = width / shelves;
        for (std::int32_t place = 0; place < shelves; ++place) {
            const std::int32_t half = percent_of(room, rolls.between(28, 41));
            const std::int32_t loose = room / 2 - half - percent_of(room, 5);
            made.paths.push_back(shelf(rolls, place * room + room / 2 + rolls.between(-loose, loose), half,
                                       row + rolls.between(-30, 30)));
        }
    }

    return made;
}

}  // namespace

LandscapePaths landscape_paths(LandscapeShape shape, std::int32_t width, std::int32_t height, std::uint32_t seed) {
    Rolls rolls(seed);
    switch (shape) {
    case LandscapeShape::MANY_ISLANDS:
        return many_islands(width, height, rolls);
    case LandscapeShape::SKY_ISLANDS:
        return sky_islands(width, height, rolls);
    case LandscapeShape::FORTS:
        return forts(width, height, rolls);
    case LandscapeShape::TOWERS:
        return towers(width, height, rolls);
    case LandscapeShape::FLAT:
        return flat(width, height, rolls);
    default:
        break;
    }

    // WA.exe's eight.
    LandscapePaths made;
    made.paths.push_back(preset(shape, width, height));
    if (!cavern_shape(shape)) {
        add_tunnels(made.tunnels, rolls, width, height, percent_of(height, ISLAND_TUNNELS_FROM));
    }

    return made;
}

}  // namespace wh::assets::landgen
