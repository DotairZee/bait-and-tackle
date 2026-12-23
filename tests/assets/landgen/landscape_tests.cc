// SPDX-License-Identifier: GPL-3.0-or-later
// wh::assets::draw_landscape: WA.exe's shapes as its generator draws them,
// the shapes of our own at every kind of size, and every refusal.
#include <landgen/landscape_paths.hh>

#include <wh/assets/landgen/landscape.hh>
#include <wh/assets/landgen/random_terrain.hh>
#include <wh/assets/maps/land.hh>
#include <wh/assets/maps/map.hh>

#include <support/archive_builder.hh>
#include <support/level_archive_builder.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using wh::assets::cavern_shape;
using wh::assets::DirArchive;
using wh::assets::draw_landscape;
using wh::assets::LandBuildError;
using wh::assets::LANDSCAPE_SHAPES;
using wh::assets::LandscapeRequest;
using wh::assets::LandscapeShape;
using wh::assets::MapPicture;
using wh::assets::landgen::landscape_paths;
using wh::assets::landgen::LandscapePaths;
using wh::assets::test::level_archive;
using wh::assets::test::terrain_records;
using wh::assets::test::without;

namespace {

constexpr std::int32_t ONE = 0x10000;

LandscapeRequest request(LandscapeShape shape) {
    return LandscapeRequest{
        .shape = shape, .seed = 0x1234, .object_seed = 0x5678, .objects_percent = 100, .bridges_percent = 100};
}

// The bare land: no bridge and no object.
LandscapeRequest bare(LandscapeShape shape, std::uint16_t width, std::uint16_t height, std::uint32_t seed) {
    return LandscapeRequest{.shape = shape, .width = width, .height = height, .seed = seed};
}

MapPicture drawn(const LandscapeRequest& landscape) {
    auto picture = draw_landscape(landscape, level_archive(terrain_records()));
    REQUIRE(picture);
    REQUIRE(picture->pixels.size() == std::size_t{landscape.width} * landscape.height);
    return std::move(*picture);
}

bool land_at(const MapPicture& picture, std::size_t x, std::size_t y) {
    return picture.pixels[y * picture.width + x] != 0;
}

// The land's share of the map, in percent.
std::size_t cover(const MapPicture& picture) {
    const auto land = std::ranges::count_if(picture.pixels, [](std::uint8_t pixel) { return pixel != 0; });
    return static_cast<std::size_t>(land) * 100 / picture.pixels.size();
}

LandBuildError error_of(const LandscapeRequest& landscape, const DirArchive& level) {
    const auto picture = draw_landscape(landscape, level);
    REQUIRE_FALSE(picture);
    return picture.error().error;
}

}  // namespace

TEST_CASE("at 1920 x 696 the first eight shapes are WA.exe's islands and caverns, pixel for pixel", "[landgen]") {
    const std::int32_t shape = GENERATE(Catch::Generators::range(0, 8));
    CAPTURE(shape);
    const MapPicture picture = drawn(request(static_cast<LandscapeShape>(shape)));

    const wh::assets::TerrainRequest terrain{.theme_directory = "Data\\Level\\Snow",
                                             .water_directory = "Data\\water\\blue",
                                             .seed = 0x1234,
                                             .object_seed = 0x5678,
                                             .cavern = shape / 4,
                                             .variant = shape % 4,
                                             .objects_percent = 100,
                                             .bridges_percent = 100};
    const auto file = build_random_terrain(terrain, level_archive(terrain_records()));
    REQUIRE(file);
    wh::assets::PaletteRegistry registry(1, 255);
    const auto land = wh::assets::read_land(*file, registry);
    REQUIRE(land);
    std::size_t apart = 0;
    for (std::int32_t y = 0; y < 696; ++y) {
        for (std::int32_t x = 0; x < 1920; ++x) {
            const std::uint8_t ours = picture.pixels[static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)];
            const std::uint8_t original = land->art.pixel(x, y);
            const bool same =
                ours == 0 ? original == 0 : original != 0 && picture.palette[ours] == registry.colour(original);
            // The girders under the worms' places are the match's, put in
            // after the art.
            const bool girder = original != 0 && registry.colour(original) == wh::assets::test::GIRDER_COLOUR;
            apart += same || girder ? 0U : 1U;
        }
    }

    CHECK(apart == 0);
    CHECK(cavern_shape(static_cast<LandscapeShape>(shape)) == (shape >= 4));
}

TEST_CASE("the same request draws the same land, and another seed another land", "[landgen]") {
    for (const LandscapeShape shape : {LandscapeShape::MANY_ISLANDS, LandscapeShape::TOWERS}) {
        const LandscapeRequest once = request(shape);
        CHECK(drawn(once) == drawn(once));
        LandscapeRequest other = once;
        other.seed = 0x4321;
        CHECK(drawn(once) != drawn(other));
    }
}

TEST_CASE("a landscape is drawn at sizes WA.exe's generator doesn't make", "[landgen]") {
    struct Size {
        std::uint16_t width;
        std::uint16_t height;
    };

    const Size size = GENERATE(Size{1280, 464}, Size{3840, 1392}, Size{1440, 1600});
    CAPTURE(size.width, size.height);
    const LandscapeShape shape = GENERATE(LandscapeShape::VALLEY, LandscapeShape::CAVE, LandscapeShape::MANY_ISLANDS,
                                          LandscapeShape::SKY_ISLANDS, LandscapeShape::FORTS);
    CAPTURE(static_cast<int>(shape));
    const MapPicture picture = drawn(bare(shape, size.width, size.height, 7));
    CHECK(picture.width == size.width);
    CHECK(picture.height == size.height);
    CHECK(cover(picture) >= 5);
    CHECK(cover(picture) <= 85);
    // Entry 0 is black and stands for no land.
    CHECK(picture.palette[0] == wh::assets::Rgb{});
    CHECK(picture.palette_count > 1);
}

TEST_CASE("each shape of our own has the land its name says", "[landgen]") {
    const MapPicture sky = drawn(bare(LandscapeShape::SKY_ISLANDS, 1920, 696, 3));
    for (std::size_t x = 0; x < sky.width; ++x) {
        CHECK_FALSE(land_at(sky, x, sky.height - 1));
    }

    // The forts are each other's mirror image, water between them.
    const MapPicture forts = drawn(bare(LandscapeShape::FORTS, 1920, 696, 3));
    std::size_t unlike = 0;
    for (std::size_t y = 0; y < forts.height; ++y) {
        CHECK_FALSE(land_at(forts, forts.width / 2, y));
        for (std::size_t x = 0; x < forts.width / 2; ++x) {
            unlike += land_at(forts, x, y) == land_at(forts, forts.width - 1 - x, y) ? 0U : 1U;
        }
    }

    // The grass of a wall's two sides may part by a pixel.
    CHECK(unlike < forts.pixels.size() / 200);

    // Flat: nothing above the middle, land right across under it.
    const MapPicture flat = drawn(bare(LandscapeShape::FLAT, 1920, 696, 3));
    for (std::size_t x = flat.width / 4; x < flat.width * 3 / 4; ++x) {
        CHECK_FALSE(land_at(flat, x, flat.height / 2));
        CHECK(land_at(flat, x, flat.height * 9 / 10));
    }

    // Towers: many of them, water between.
    const MapPicture towers = drawn(bare(LandscapeShape::TOWERS, 1920, 696, 3));
    std::size_t feet = 0;
    for (std::size_t x = 1; x < towers.width; ++x) {
        const std::size_t foot = towers.height - 2;
        feet += land_at(towers, x, foot) && !land_at(towers, x - 1, foot) ? 1U : 0U;
    }

    CHECK(feet >= 6);
}

TEST_CASE("the shapes' outlines stay inside the map at every size", "[landgen]") {
    for (std::int32_t shape = 8; shape < LANDSCAPE_SHAPES; ++shape) {
        for (const auto& [width, height] : std::initializer_list<std::pair<std::int32_t, std::int32_t>>{
                 {640, 256}, {1280, 464}, {1920, 696}, {3840, 696}, {1440, 1600}, {5120, 5120}}) {
            for (std::uint32_t seed = 0; seed < 40; ++seed) {
                CAPTURE(shape, width, height, seed);
                const LandscapePaths paths = landscape_paths(static_cast<LandscapeShape>(shape), width, height, seed);
                std::size_t outside = 0;
                for (const auto& path : paths.paths) {
                    REQUIRE(path.points.size() >= 4);
                    outside += static_cast<std::size_t>(std::ranges::count_if(path.points, [&](const auto& point) {
                        return point.x < 0 || point.y < 0 || point.x > width * ONE || point.y > height * ONE;
                    }));
                }

                CHECK(outside == 0);
            }
        }
    }
}

TEST_CASE("a larger land has as many more bridges and objects as it is larger", "[landgen]") {
    // Rocks are the theme's one object, in a colour of their own.
    const auto rocks = [](std::uint16_t width, std::uint16_t height) {
        LandscapeRequest landscape = bare(LandscapeShape::FLAT, width, height, 5);
        landscape.objects_percent = 50;
        const MapPicture picture = drawn(landscape);
        return std::ranges::count_if(picture.pixels, [&](std::uint8_t pixel) {
            return picture.palette[pixel] == wh::assets::test::ROCK_COLOUR;
        });
    };
    const auto classic = rocks(1920, 696);
    const auto huge = rocks(3840, 1392);
    CHECK(classic > 0);
    CHECK(huge > 2 * classic);
}

TEST_CASE("a landscape of more than 65 colours is cut to 65, and keeps its shape", "[landgen]") {
    // Shades from nearly black up, the darkest of which the cut makes black.
    constexpr std::uint8_t SHADES = 200;
    std::vector<wh::assets::Rgb> colours;
    colours.reserve(SHADES);
    for (std::uint8_t shade = 0; shade < SHADES; ++shade) {
        colours.push_back({.red = static_cast<std::uint8_t>(shade / 2), .green = shade, .blue = 1});
    }

    const auto textured = [&colours](std::uint8_t shades) {
        auto records = without(terrain_records(), "text.img");
        const std::vector<wh::assets::Rgb> used(colours.begin(), colours.begin() + shades);
        records.push_back(
            {"text.img", wh::assets::test::palette_picture(256, 256, used, [shades](std::uint16_t x, std::uint16_t y) {
                 return static_cast<std::uint8_t>(1 + ((x + y) % shades));
             })});
        return level_archive(records);
    };
    const LandscapeRequest flat = bare(LandscapeShape::FLAT, 640, 256, 1);
    const auto cut = draw_landscape(flat, textured(SHADES));
    REQUIRE(cut);
    CHECK(cut->palette_count == wh::assets::MOST_LANDSCAPE_COLOURS);

    // The same land in few enough colours isn't cut.
    const auto whole = draw_landscape(flat, textured(8));
    REQUIRE(whole);
    CHECK(whole->palette_count < wh::assets::MOST_LANDSCAPE_COLOURS);
    REQUIRE(cut->pixels.size() == whole->pixels.size());
    const auto solid = [](std::uint8_t pixel) { return pixel != 0; };
    CHECK(std::ranges::equal(cut->pixels, whole->pixels, {}, solid, solid));
}

TEST_CASE("a landscape of a size no landscape has, or on a theme that doesn't read, is refused", "[landgen]") {
    const DirArchive level = level_archive(terrain_records());

    struct Size {
        std::uint16_t width;
        std::uint16_t height;
    };

    for (const auto& [width, height] :
         {Size{632, 696}, Size{5128, 696}, Size{1924, 696}, Size{1920, 248}, Size{1920, 5128}, Size{1920, 700}}) {
        CAPTURE(width, height);
        CHECK(error_of(bare(LandscapeShape::VALLEY, width, height, 1), level) == LandBuildError::PICTURE_INVALID);
    }

    CHECK(error_of(request(LandscapeShape::VALLEY), level_archive(without(terrain_records(), "grass.img"))) ==
          LandBuildError::THEME_UNREADABLE);
    LandscapeRequest tiny = request(LandscapeShape::VALLEY);
    tiny.outline_capacity = 10;
    CHECK(error_of(tiny, level) == LandBuildError::OUTLINE_OVERFLOW);
}

TEST_CASE("a tall island whose tunnels have more points than the capacity is refused", "[landgen]") {
    const DirArchive level = level_archive(terrain_records());
    LandscapeRequest tall = bare(LandscapeShape::VALLEY, 2560, 1600, 1);
    LandscapeRequest cavern = bare(LandscapeShape::CAVE, 2560, 1600, 1);
    // Room for one outline, and not for the rows of tunnels.
    constexpr std::size_t ONE_OUTLINE = 250;
    tall.outline_capacity = ONE_OUTLINE;
    cavern.outline_capacity = ONE_OUTLINE;
    CHECK(error_of(tall, level) == LandBuildError::OUTLINE_OVERFLOW);
    CHECK(wh::assets::draw_landscape(cavern, level).has_value());
}
