// SPDX-License-Identifier: GPL-3.0-or-later
// The passes a generated land goes through whatever drew its shape: the
// theme's texture, grass, bridges and objects. Private to wh-assets.
#pragma once

#include <landgen/generator.hh>
#include <landgen/theme_art.hh>

#include <wh/assets/dir_archive.hh>
#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/maps/level_objects.hh>
#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/palette_registry.hh>

#include <cstdint>
#include <expected>
#include <vector>

namespace wh::assets::landgen {

// 32 * percent / 100 bridges and objects.
inline constexpr std::int32_t TRIES_PER_HUNDRED = 32;

// How many bridges and objects the generator tries to place.
struct ObjectTries {
    std::int32_t bridges = 0;
    std::int32_t objects = 0;
};

// What a theme's Level.dir gives a generated land.
struct TerrainTheme {
    Image texture;
    ThemeArt art;
    std::vector<LevelObject> objects;
};

// The theme with style 0, its colours into `registry` in the game's order.
// Refused when a picture is missing that `tries` or the generator needs.
[[nodiscard]] std::expected<TerrainTheme, LandBuildFailure> load_terrain_theme(const DirArchive& level,
                                                                               ObjectTries tries,
                                                                               PaletteRegistry& registry);

// The generator draws with `theme`, which outlives it.
void take_theme(Generator& generator, const TerrainTheme& theme);

// The subdivision's complexity and range from the seed, which the random
// state starts at.
void set_complexity(Generator& generator, std::uint32_t seed);

// The land drawn takes its texture, its grass (`edge` as apply_grass takes
// it) and both masks; then, each from `object_seed`, its bridges and its
// objects; and the cells are classified again.
void dress_land(Generator& generator, std::int32_t edge, std::uint32_t object_seed, ObjectTries tries);

}  // namespace wh::assets::landgen
