// SPDX-License-Identifier: GPL-3.0-or-later
// The passes a generated land goes through whatever drew its shape.
#include <landgen/terrain_pass.hh>

#include <landgen/placement.hh>
#include <landgen/surface.hh>

#include <wh/assets/landgen/random_terrain.hh>

#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace wh::assets::landgen {

namespace {

constexpr std::int32_t COMPLEXITY_BASE = 101;  // the seed's remainder and quotient by it
constexpr std::int32_t COMPLEXITY_SCALE = 50;
constexpr std::int32_t HALF = 0x8000;

std::expected<Image, LandBuildFailure> required_picture(const DirArchive& level, std::string_view name,
                                                        PaletteRegistry& registry) {
    auto picture = load_picture(level, name, registry);
    if (!picture) {
        return std::unexpected(picture.error());
    }

    if (!*picture) {
        return std::unexpected(build_failure(LandBuildError::THEME_UNREADABLE, std::string(name)));
    }

    return std::move(**picture);
}

}  // namespace

std::expected<TerrainTheme, LandBuildFailure> load_terrain_theme(const DirArchive& level, ObjectTries tries,
                                                                 PaletteRegistry& registry) {
    auto texture = required_picture(level, "text.img", registry);
    if (!texture) {
        return std::unexpected(texture.error());
    }

    if (!texture_readable(*texture)) {
        return std::unexpected(build_failure(LandBuildError::THEME_UNREADABLE, "text.img"));
    }

    auto art = load_theme_art(level, RANDOM_TERRAIN_QUOTA, registry);
    if (!art) {
        return std::unexpected(art.error());
    }

    if (!art->grass) {
        return std::unexpected(build_failure(LandBuildError::THEME_UNREADABLE, "grass.img"));
    }

    auto objects = read_level_objects(level, registry);
    if (!objects) {
        return std::unexpected(build_failure(LandBuildError::THEME_UNREADABLE, objects.error().name));
    }

    if (tries.bridges != 0 && (!art->bridge_left || !art->bridge || !art->bridge_right)) {
        return std::unexpected(build_failure(LandBuildError::THEME_UNREADABLE, "bridge.img"));
    }

    if (tries.objects != 0 && !check_object_placement(*objects)) {
        return std::unexpected(build_failure(LandBuildError::THEME_UNREADABLE, "index.txt"));
    }

    return TerrainTheme{.texture = std::move(*texture), .art = std::move(*art), .objects = std::move(*objects)};
}

void take_theme(Generator& generator, const TerrainTheme& theme) {
    const auto picture = [](const std::optional<Image>& image) { return image ? &*image : nullptr; };
    generator.texture = &theme.texture;
    generator.grass = picture(theme.art.grass);
    generator.bridge_left = picture(theme.art.bridge_left);
    generator.bridge = picture(theme.art.bridge);
    generator.bridge_right = picture(theme.art.bridge_right);
    generator.objects = theme.objects;
}

void set_complexity(Generator& generator, std::uint32_t seed) {
    const auto signed_seed = static_cast<std::int32_t>(seed);
    const std::ldiv_t parts = std::ldiv(signed_seed, COMPLEXITY_BASE);
    const auto remainder = static_cast<std::int32_t>(parts.rem);
    const auto quotient = static_cast<std::int32_t>(parts.quot % COMPLEXITY_BASE);
    generator.complexity[0] = remainder * 0x10000 / COMPLEXITY_SCALE + HALF;
    generator.complexity[1] = quotient * 0x10000 / COMPLEXITY_SCALE + HALF;
    generator.random = seed;
    const std::uint32_t first = advance_random(generator);
    const std::uint32_t second = advance_random(generator);
    generator.complexity[2] = static_cast<std::int32_t>(first & 0xFFFF) + 0x10000;
    generator.complexity[3] = static_cast<std::int32_t>((second >> 1) & 0x7FFF) + 0x10000;
}

void dress_land(Generator& generator, std::int32_t edge, std::uint32_t object_seed, ObjectTries tries) {
    apply_texture(generator);
    apply_grass(generator, edge);
    build_mask_from_art(generator, generator.display);
    build_mask_from_art(generator, generator.collision);
    generator.random = object_seed;
    place_bridges(generator, tries.bridges);
    generator.random = object_seed;
    place_objects(generator, tries.objects);
    classify_cells(generator, 0, 0, generator.width / 8, generator.height / 8);
}

}  // namespace wh::assets::landgen
