// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/shot_picture.hh>

#include <world/entities.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::sim {

namespace {

using math::wrapping_abs;
using math::wrapping_add;
using math::wrapping_sub;

// A picture's rows are whole 32-bit words.
[[nodiscard]] std::size_t stride_of(std::int32_t width) {
    return (((static_cast<std::size_t>(width) + 7) / 8) + 3) & ~std::size_t{3};
}

[[nodiscard]] bool bit(const CollisionMask& mask, std::int32_t x, std::int32_t y) {
    const std::size_t at = (static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x >> 3);
    return ((mask.rows[at] >> (x & 7)) & 1U) != 0;
}

void put(CollisionMask& mask, std::int32_t x, std::int32_t y, bool solid) {
    const std::size_t at = (static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x >> 3);
    const auto pixel = static_cast<std::uint8_t>(1U << (x & 7));
    mask.rows[at] = static_cast<std::uint8_t>(solid ? (mask.rows[at] | pixel) : (mask.rows[at] & ~pixel));
}

enum class Draw : std::uint8_t {
    COPY,  // the shape's clear pixels clear the picture's
    ADD,   // only its solid pixels count
};

// Draws a shape's mask with its top-left at (left, top), clipped to the
// picture.
void draw(CollisionMask& picture, const CollisionMask& shape, std::int32_t left, std::int32_t top, Draw how) {
    for (std::int32_t row = 0; row < shape.height; ++row) {
        const std::int32_t y = top + row;
        if (y < 0 || y >= picture.height) {
            continue;
        }

        for (std::int32_t column = 0; column < shape.width; ++column) {
            const std::int32_t x = left + column;
            if (x < 0 || x >= picture.width) {
                continue;
            }

            const bool solid = bit(shape, column, row);
            if (solid || how == Draw::COPY) {
                put(picture, x, y, solid);
            }
        }
    }
}

// Draws the targetable entities of the layers, apart from the worm, in
// layer and slot order.
void draw_layers(CollisionMask& picture, const MatchState& match, ObjectId worm, std::uint32_t layers, Draw how) {
    for (std::uint32_t layer = 0; layer < WORLD_LAYER_COUNT; ++layer) {
        if ((layers & (1U << layer)) == 0) {
            continue;
        }

        const SlotList& list = match.world.layers[layer];
        for (std::size_t index = 0; index < list.size(); ++index) {
            const ObjectId id = list[index];
            const EntityBase* const entity = entity_of(match, id);
            if (entity == nullptr || id == worm || entity->block.targetable == 0) {
                continue;
            }

            const std::uint32_t shape_id = entity->block.shape;
            if (shape_id >= SHAPE_COUNT || !match.setup.shapes[shape_id]) {
                continue;
            }

            const CollisionShape& shape = match.setup.shapes[shape_id].value();
            const CollisionMask& mask = shape.landscape ? match.landscape.mask : shape.mask;
            // The words of the pixel position, as 16-bit values.
            const std::int32_t x = static_cast<std::int16_t>(entity->block.x.whole());
            const std::int32_t y = static_cast<std::int16_t>(entity->block.y.whole());
            draw(picture, mask, x - shape.hot_x, y - shape.hot_y, how);
        }
    }
}

}  // namespace

CollisionMask shot_picture(const MatchState& match, ObjectId worm) {
    const std::int32_t width = match.setup.map_width;
    const std::int32_t height = match.setup.map_height;
    CollisionMask picture{.width = width,
                          .height = height,
                          .stride = stride_of(width),
                          .rows = std::vector<std::uint8_t>(stride_of(width) * static_cast<std::size_t>(height))};
    const std::uint32_t layers = match.objects.get<Worm>(worm).entity.block.collides_with;
    const std::uint32_t landscape = layer_bit(Layer::LANDSCAPE);
    draw_layers(picture, match, worm, layers & landscape, Draw::COPY);
    draw_layers(picture, match, worm, layers & ~landscape, Draw::ADD);
    return picture;
}

bool picture_solid(const CollisionMask& picture, std::int32_t x, std::int32_t y) {
    return x >= 0 && y >= 0 && x < picture.width && y < picture.height && bit(picture, x, y);
}

bool picture_solid_around(const CollisionMask& picture, std::int32_t x, std::int32_t y, std::int32_t reach) {
    struct Offset {
        std::int32_t x;
        std::int32_t y;
    };

    static constexpr std::array<Offset, 8> AROUND{
        {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {0, 0}, {-1, 1}, {0, 1}, {1, 1}}};
    return std::ranges::any_of(
        AROUND, [&](Offset at) { return picture_solid(picture, x + (at.x * reach), y + (at.y * reach)); });
}

bool trace_hits(const CollisionMask& picture, std::int32_t& x, std::int32_t& y, std::int32_t to_x, std::int32_t to_y) {
    static constexpr std::int32_t REACH = 4;
    static constexpr std::int32_t SPACING = 6;

    const std::int32_t from_x = x;
    const std::int32_t from_y = y;
    const std::int32_t step_x = wrapping_sub(to_x, from_x);
    const std::int32_t step_y = wrapping_sub(to_y, from_y);
    const std::int32_t points = ((wrapping_add(wrapping_abs(step_x), wrapping_abs(step_y)) >> 16) / SPACING) + 1;
    // Only a step of 2^31 or more can come to no points (where WA.exe's
    // division faults) or fewer.
    if (points <= 0) {
        return false;
    }

    std::int32_t along_x = 0;
    std::int32_t along_y = 0;
    for (std::int32_t point = 0; point <= points; ++point) {
        x = wrapping_add(along_x / points, from_x);
        y = wrapping_add(along_y / points, from_y);
        if (picture_solid_around(picture, x >> 16, y >> 16, REACH)) {
            return true;
        }

        along_x = wrapping_add(along_x, step_x);
        along_y = wrapping_add(along_y, step_y);
    }

    return false;
}

}  // namespace wh::sim
