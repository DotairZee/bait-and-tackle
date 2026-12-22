// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/landgen/landscape.hh>
#include <wh/assets/maps/map.hh>
#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/match_map.hh>

#include <support/level_archive_builder.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>
#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace {

using wh::assets::LandscapeShape;
using wh::assets::MapHeader;
using wh::game::build_match_map;
using wh::game::fit_landscape;
using wh::game::fitting_size;
using wh::game::Landscape;
using wh::game::landscape_extent;
using wh::game::landscape_header;
using wh::game::landscape_shape;
using wh::game::landscape_thm;
using wh::game::LandscapeSeeds;
using wh::game::LandscapeSize;
using wh::game::LandscapeType;
using wh::game::original_landscape;
using wh::game::read_seed_text;
using wh::game::seed_text;
using wh::match_setup::test::SyntheticGame;

constexpr std::uint32_t FOREST = 11;
constexpr std::uint32_t SEED = 0x1234'5678;

MapHeader header(std::uint32_t seed) {
    return MapHeader{.seed = seed,
                     .object_seed = wh::assets::roll_seed(seed),
                     .cavern = 0,
                     .variant = 0,
                     .no_indestructible_border = 1,
                     .objects_percent = 30,
                     .bridges_percent = 30,
                     .water_percent = 0,
                     .terrain_word = wh::assets::pack_terrain({.index = FOREST, .version = 0}),
                     .reserved = 0,
                     .spawn_quota = wh::assets::DEFAULT_SPAWN_QUOTA};
}

Landscape landscape(LandscapeType type, LandscapeSize size, std::uint32_t seed = SEED) {
    return Landscape{.header = header(seed), .type = type, .size = size, .fitted = size};
}

// A game whose Forest theme is there for generated and for picture maps.
void install_themes(SyntheticGame& game) {
    wh::testing::install_match_files(game);
    game.archive(wh::assets::land_level_archive_path(wh::assets::ThmType::PNG, FOREST).value(),
                 wh::assets::test::terrain_records());
}

}  // namespace

TEST_CASE("Auto's size gives a match's worms and teams the ground they need, on each shape's own land", "[game]") {
    const auto size = [](std::size_t teams, std::size_t each) {
        return fitting_size(LandscapeShape::VALLEY, {.teams = teams, .worms = teams * each});
    };
    CHECK(size(0, 0) == LandscapeSize::CLASSIC);
    CHECK(size(2, 4) == LandscapeSize::CLASSIC);
    CHECK(size(4, 1) == LandscapeSize::CLASSIC);
    CHECK(size(4, 4) == LandscapeSize::LARGE);
    CHECK(size(6, 8) == LandscapeSize::VERY_LARGE);
    CHECK(size(10, 8) == LandscapeSize::GIANT);
    // Past every match, the largest.
    CHECK(size(100, 8) == LandscapeSize::GIANT);

    // Worms alone push it up, and a land of little ground is larger sooner.
    CHECK(fitting_size(LandscapeShape::VALLEY, {.teams = 2, .worms = 16}) == LandscapeSize::LARGE);
    // WA.exe's own maps have fewer places than ours of their size.
    CHECK(fitting_size(LandscapeShape::TUNNELS, {.teams = 2, .worms = 16}) == LandscapeSize::LARGE);
    CHECK(fitting_size(LandscapeShape::MANY_ISLANDS, {.teams = 2, .worms = 16}) == LandscapeSize::CLASSIC);
    // Neither more teams nor more worms ever make it smaller.
    for (std::int32_t shape = 0; shape < wh::assets::LANDSCAPE_SHAPES; ++shape) {
        const auto sized = [shape](std::size_t teams, std::size_t worms) {
            return static_cast<int>(fitting_size(static_cast<LandscapeShape>(shape), {.teams = teams, .worms = worms}));
        };
        for (std::size_t teams = 1; teams <= 10; ++teams) {
            for (std::size_t worms = teams; worms <= 8 * teams; ++worms) {
                CAPTURE(shape, teams, worms);
                CHECK(sized(teams, worms) <= sized(teams + 1, worms));
                CHECK(sized(teams, worms) <= sized(teams, worms + 1));
                // Each worm has a place, and the mines have some left.
                const auto fitted = static_cast<LandscapeSize>(sized(teams, worms));
                CHECK(landscape_extent(fitted).worm_places >= worms + 8);
            }
        }
    }
}

TEST_CASE("a landscape of Auto's size follows the teams that come and go, and one of its own size stays", "[game]") {
    Landscape map = wh::game::new_landscape(header(SEED), {.teams = 2, .worms = 8});
    CHECK(map.type == LandscapeType::SINGLE_ISLAND);
    CHECK(map.size == LandscapeSize::AUTO);
    CHECK(map.fitted == LandscapeSize::CLASSIC);

    // A third team and a fourth, then one leaves: only the size moves.
    CHECK(fit_landscape(map, {.teams = 4, .worms = 16}));
    CHECK(map.fitted == LandscapeSize::LARGE);
    CHECK_FALSE(fit_landscape(map, {.teams = 4, .worms = 17}));
    CHECK(map.header == header(SEED));
    CHECK(fit_landscape(map, {.teams = 2, .worms = 8}));
    CHECK(map.fitted == LandscapeSize::CLASSIC);

    Landscape wide = landscape(LandscapeType::FORTS, LandscapeSize::WIDE);
    CHECK_FALSE(fit_landscape(wide, {.teams = 10, .worms = 80}));
    CHECK(wide.fitted == LandscapeSize::WIDE);
}

TEST_CASE("a Random land's shape is its seed's, at every size, and some seed gives each shape", "[game]") {
    std::vector<bool> seen(static_cast<std::size_t>(wh::assets::LANDSCAPE_SHAPES));
    for (std::uint32_t seed = 0; seed < 400; ++seed) {
        const LandscapeShape shape = landscape_shape(landscape(LandscapeType::RANDOM, LandscapeSize::CLASSIC, seed));
        CHECK(landscape_shape(landscape(LandscapeType::RANDOM, LandscapeSize::GIANT, seed)) == shape);
        seen.at(static_cast<std::size_t>(shape)) = true;
    }

    CHECK(seen == std::vector<bool>(seen.size(), true));
}

TEST_CASE("only WA.exe's outlines at its one size are a map file of a header alone", "[game]") {
    SyntheticGame game;
    install_themes(game);
    const Landscape cave = landscape(LandscapeType::TUNNELS, LandscapeSize::CLASSIC);
    REQUIRE(original_landscape(cave));
    MapHeader expected = header(SEED);
    expected.cavern = 1;
    expected.variant = 1;
    CHECK(landscape_header(cave) == expected);
    CHECK(landscape_thm(cave, game.folder().root()) == wh::assets::write_generated_thm(expected));
    // The match's map is that header's.
    CHECK(build_match_map(cave, game.folder().root()) == build_match_map(expected, game.folder().root()));

    CHECK_FALSE(original_landscape(landscape(LandscapeType::FORTS, LandscapeSize::CLASSIC)));
    CHECK_FALSE(original_landscape(landscape(LandscapeType::TUNNELS, LandscapeSize::LARGE)));
}

TEST_CASE("another landscape is a picture map of its size, which reads back, builds and has its worms' places",
          "[game]") {
    SyntheticGame game;
    install_themes(game);
    const LandscapeSize size = GENERATE(LandscapeSize::SMALL, LandscapeSize::LARGE, LandscapeSize::TALL);
    const LandscapeType type = GENERATE(LandscapeType::OPEN_CAVERN, LandscapeType::FORTS);
    CAPTURE(static_cast<int>(size), static_cast<int>(type));
    const Landscape map = landscape(type, size);
    const auto file = landscape_thm(map, game.folder().root());
    REQUIRE(file);
    const auto thm = wh::assets::read_thm(*file);
    REQUIRE(thm);
    CHECK(thm->type == wh::assets::ThmType::PNG);
    CHECK(thm->header == landscape_header(map));
    CHECK(thm->picture.value().width == landscape_extent(size).width);
    CHECK(thm->picture.value().height == landscape_extent(size).height);
    CHECK(thm->picture.value().palette_count <= 113);
    // The same settings, the same file.
    CHECK(landscape_thm(map, game.folder().root()) == file);

    const auto built = build_match_map(map, game.folder().root());
    REQUIRE(built);
    CHECK(built->theme == "Forest");
    CHECK(built->worm_places >= landscape_extent(size).worm_places);
    CHECK(built == build_match_map(wh::game::MapFile{.thm = *file}, game.folder().root()));
}

TEST_CASE("a landscape isn't made without its theme, or with one that lacks a picture", "[game]") {
    const wh::testing::TempFolder empty("wh-app-game-landscape");
    const Landscape map = landscape(LandscapeType::FLAT, LandscapeSize::SMALL);
    CHECK(landscape_thm(map, empty.root()).error() == "the map's theme isn't in the game's folder");
    CHECK(build_match_map(map, empty.root()).error() == "the map's theme isn't in the game's folder");
    Landscape beyond = map;
    beyond.header.terrain_word = wh::assets::pack_terrain({.index = 200, .version = 0});
    CHECK_FALSE(landscape_thm(beyond, empty.root()));

    SyntheticGame game;
    wh::testing::install_match_files(game);
    game.archive(wh::assets::land_level_archive_path(wh::assets::ThmType::GENERATED, FOREST).value(),
                 wh::assets::test::without(wh::assets::test::terrain_records(), "grass.img"));
    CHECK(landscape_thm(map, game.folder().root()).error() == "the map can't be drawn: grass.img");
}

TEST_CASE("a seed shows as a number, with the object seed after a colon where New objects moved it", "[game]") {
    MapHeader map = header(42);
    CHECK(seed_text(map) == "42");
    CHECK(read_seed_text("42") == LandscapeSeeds{.seed = 42, .object_seed = wh::assets::roll_seed(42)});
    map.object_seed = 7;
    CHECK(seed_text(map) == "42:7");
    CHECK(read_seed_text(" 42:7\t") == LandscapeSeeds{.seed = 42, .object_seed = 7});
    CHECK(read_seed_text("4294967295") ==
          LandscapeSeeds{.seed = 0xFFFF'FFFF, .object_seed = wh::assets::roll_seed(0xFFFF'FFFF)});

    const std::string_view none =
        GENERATE(as<std::string_view>{}, "", " ", "x", "42:", ":7", "42:x", "4294967296", "-1", "4 2");
    CAPTURE(none);
    CHECK(read_seed_text(none) == std::nullopt);
}

TEST_CASE("every shape at Auto's size has a place for each worm of every match, and some for its mines", "[game]") {
    SyntheticGame game;
    install_themes(game);
    const auto type = static_cast<LandscapeType>(GENERATE(Catch::Generators::range(0, wh::assets::LANDSCAPE_SHAPES)));
    const std::uint32_t seed = GENERATE(as<std::uint32_t>{}, 1U, SEED, 0xFEDC'BA98U);
    CAPTURE(static_cast<int>(type), seed);
    // The most worms each of Auto's sizes is given, for this shape.
    std::vector<std::size_t> most(static_cast<std::size_t>(wh::game::LANDSCAPE_SIZES));
    for (const std::size_t teams : {2U, 4U, 6U, 8U, 10U}) {
        for (const std::size_t each : {1U, 4U, 8U}) {
            const LandscapeSize size =
                fitting_size(static_cast<LandscapeShape>(type), {.teams = teams, .worms = teams * each});
            std::size_t& worms = most.at(static_cast<std::size_t>(size));
            worms = std::max(worms, teams * each);
        }
    }

    for (std::size_t size = 0; size < most.size(); ++size) {
        if (most[size] == 0) {
            continue;
        }

        CAPTURE(size, most[size]);
        const Landscape map = landscape(type, static_cast<LandscapeSize>(size), seed);
        const auto built = build_match_map(map, game.folder().root());
        REQUIRE(built);
        CHECK(built->worm_places >= most[size] + 8);
    }
}
