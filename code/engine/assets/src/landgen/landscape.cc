// SPDX-License-Identifier: GPL-3.0-or-later
// The landscapes: the shape's outlines through the generator, and the art
// it draws as a PNG map's picture.
#include <wh/assets/landgen/landscape.hh>

#include <landgen/fixed_math.hh>
#include <landgen/generator.hh>
#include <landgen/landscape_paths.hh>
#include <landgen/outline.hh>
#include <landgen/picture_ops.hh>
#include <landgen/terrain_pass.hh>
#include <landgen/theme_art.hh>

#include <wh/assets/landgen/island.hh>
#include <wh/assets/pictures/colour_cut.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/paletted_picture.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/assets/pictures/rgb_picture.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace wh::assets {

namespace {

constexpr std::uint16_t LEAST_WIDTH = 640;
constexpr std::uint16_t LEAST_HEIGHT = 256;
constexpr std::uint16_t SIZE_STEP = 8;
constexpr std::int32_t HUNDRED = 100;
constexpr std::int32_t CLASSIC_AREA = std::int32_t{RANDOM_TERRAIN_WIDTH} * RANDOM_TERRAIN_HEIGHT;
// The generator's edge for a new map's grass (TerrainRequest::edge).
constexpr std::int32_t NEW_MAP_EDGE = -1;

bool valid_side(std::uint16_t side, std::uint16_t least) {
    return side >= least && side <= MOST_LANDSCAPE_SIDE && side % SIZE_STEP == 0;
}

// 32 * percent / 100 for 1920 x 696, and as many more as the map is larger.
std::int32_t tries_of(std::int32_t percent, std::int32_t area) {
    const std::int64_t tries = std::int64_t{landgen::TRIES_PER_HUNDRED} * percent * area / CLASSIC_AREA / HUNDRED;
    return static_cast<std::int32_t>(tries);
}

// The land drawn without what the tunnels enclose; false when they overflow.
bool cut_tunnels(landgen::Generator& generator, std::span<const landgen::OutlinePath> tunnels, std::size_t capacity) {
    Image land = std::exchange(generator.art, landgen::blank_picture(8, generator.art.width, generator.art.height));
    if (!landgen::build_paths(generator, tunnels, capacity)) {
        return false;
    }

    std::ranges::transform(
        land.pixels, generator.art.pixels, land.pixels.begin(),
        [](std::uint8_t earth, std::uint8_t tunnel) { return tunnel != 0 ? std::uint8_t{0} : earth; });
    generator.art = std::move(land);
    return true;
}

void mirror_left_half(Image& art) {
    for (std::int32_t y = 0; y < art.height; ++y) {
        for (std::int32_t x = 0; x < art.width / 2; ++x) {
            landgen::set_pixel(art, art.width - 1 - x, y, art.pixel(x, y));
        }
    }
}

// The land with MOST_LANDSCAPE_COLOURS colours, as an imported picture is cut,
// but with its shape kept: what was empty stays empty, and land the cut made
// black, entry 0, takes the darkest colour instead.
PalettedPicture cut_land(const PalettedPicture& land) {
    RgbPicture coloured{.width = land.width, .height = land.height, .pixels = {}};
    coloured.pixels.reserve(land.pixels.size());
    for (const std::uint8_t pixel : land.pixels) {
        coloured.pixels.push_back(land.palette.at(pixel));
    }

    PalettedPicture cut = cut_colours(coloured, {.colours = MOST_LANDSCAPE_COLOURS - 1, .dither = true});
    const auto colours = std::span(cut.palette).first(cut.palette_count).subspan(1);
    const auto darkest = std::ranges::min_element(colours, {}, [](const Rgb& colour) {
        return std::int32_t{colour.red} + std::int32_t{colour.green} + std::int32_t{colour.blue};
    });
    const auto darkest_entry = static_cast<std::uint8_t>(std::ranges::distance(colours.begin(), darkest) + 1);
    for (std::size_t at = 0; at < cut.pixels.size(); ++at) {
        if (land.pixels[at] == 0) {
            cut.pixels[at] = 0;
        } else if (cut.pixels[at] == 0) {
            cut.pixels[at] = darkest_entry;
        }
    }

    return cut;
}

// The art's colours in the order they are first met, after entry 0, black.
MapPicture picture_of(const Image& art, const PaletteRegistry& registry) {
    PalettedPicture picture{.width = art.width, .height = art.height, .palette = {}, .palette_count = 1, .pixels = {}};
    picture.pixels.reserve(std::size_t{art.width} * art.height);
    std::array<std::uint8_t, 256> entries{};
    for (std::uint16_t y = 0; y < art.height; ++y) {
        for (const std::uint8_t pixel : art.row(y).first(art.width)) {
            if (pixel != 0 && entries[pixel] == 0) {
                entries[pixel] = static_cast<std::uint8_t>(picture.palette_count);
                picture.palette[picture.palette_count] = registry.colour(pixel);
                ++picture.palette_count;
            }

            picture.pixels.push_back(entries[pixel]);
        }
    }

    if (picture.palette_count > MOST_LANDSCAPE_COLOURS) {
        picture = cut_land(picture);
    }

    MapPicture map;
    map.width = picture.width;
    map.height = picture.height;
    map.palette = picture.palette;
    map.palette_count = picture.palette_count;
    map.pixels = std::move(picture.pixels);
    return map;
}

}  // namespace

std::expected<MapPicture, LandBuildFailure> draw_landscape(const LandscapeRequest& request, const DirArchive& level) {
    if (!valid_side(request.width, LEAST_WIDTH) || !valid_side(request.height, LEAST_HEIGHT)) {
        return std::unexpected(landgen::build_failure(LandBuildError::PICTURE_INVALID));
    }

    PaletteRegistry registry(ISLAND_REGISTRY_FIRST, ISLAND_REGISTRY_LAST);
    landgen::Generator generator;
    generator.width = request.width;
    generator.height = request.height;
    generator.cavern = cavern_shape(request.shape) ? 1 : 0;
    generator.art = landgen::blank_picture(8, request.width, request.height);
    generator.collision = landgen::blank_picture(1, request.width, request.height);
    generator.display = landgen::blank_picture(1, request.width, request.height);
    generator.cells = landgen::blank_picture(8, static_cast<std::uint16_t>(request.width / SIZE_STEP),
                                             static_cast<std::uint16_t>(request.height / SIZE_STEP));

    const std::int32_t area = std::int32_t{request.width} * request.height;
    const landgen::ObjectTries tries{.bridges = tries_of(request.bridges_percent, area),
                                     .objects = tries_of(request.objects_percent, area)};
    const auto theme = landgen::load_terrain_theme(level, tries, registry);
    if (!theme) {
        return std::unexpected(theme.error());
    }

    landgen::take_theme(generator, *theme);
    landgen::set_complexity(generator, request.seed);
    const landgen::LandscapePaths shape =
        landgen::landscape_paths(request.shape, request.width, request.height, request.seed);
    generator.complexity[0] = generator.complexity[0] * shape.roughness / HUNDRED;
    generator.complexity[1] = generator.complexity[1] * shape.roughness / HUNDRED;
    if (!landgen::build_paths(generator, shape.paths, request.outline_capacity)) {
        return std::unexpected(landgen::build_failure(LandBuildError::OUTLINE_OVERFLOW));
    }

    if (!shape.tunnels.empty() && !cut_tunnels(generator, shape.tunnels, request.outline_capacity)) {
        return std::unexpected(landgen::build_failure(LandBuildError::OUTLINE_OVERFLOW));
    }

    if (shape.mirrored) {
        mirror_left_half(generator.art);
    }

    landgen::dress_land(generator, NEW_MAP_EDGE, request.object_seed, tries);
    return picture_of(generator.art, registry);
}

}  // namespace wh::assets
