// SPDX-License-Identifier: GPL-3.0-or-later
// wh::assets::landscape -- lands of any size and of more shapes than WA.exe's
// eight, drawn by the same generator as its random terrain
// (random_terrain.hh). WA.exe makes none of them itself, so each is drawn as
// the picture of a PNG map, which it plays as any colour map. At 1920 x 696
// the first eight shapes draw the art WA.exe's own generated map has.
#pragma once

#include <wh/assets/dir_archive.hh>
#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/landgen/random_terrain.hh>
#include <wh/assets/maps/map.hh>

#include <cstddef>
#include <cstdint>
#include <expected>

namespace wh::assets {

// The land's shape. The first four are WA.exe's islands by variant, the next
// four its caverns.
enum class LandscapeShape : std::uint8_t {
    SINGLE_ISLAND,
    TWO_ISLANDS,
    LOW_ISLAND,
    VALLEY,
    CAVE,
    TUNNELS,
    FUNNEL,
    OPEN_CAVERN,
    // Islands of many widths and heights side by side, with smaller ones in
    // the air above them where the map is tall enough.
    MANY_ISLANDS,
    // Islands in the air alone, over open water.
    SKY_ISLANDS,
    // Two forts, one the other's mirror image, facing each other over water.
    FORTS,
    // Narrow towers of many heights.
    TOWERS,
    // One long island, low and nearly level.
    FLAT,
};

inline constexpr std::int32_t LANDSCAPE_SHAPES = 13;

[[nodiscard]] constexpr bool cavern_shape(LandscapeShape shape) {
    return shape >= LandscapeShape::CAVE && shape <= LandscapeShape::OPEN_CAVERN;
}

// The largest side a landscape has: past it the outline's 16.16 curve would
// wrap.
inline constexpr std::uint16_t MOST_LANDSCAPE_SIDE = 5120;

// The colours a landscape's picture has at most, black among them. A match
// has 112 for a land and what is drawn round it, and a colour map's theme
// takes 48 of them: 32 for the soil and the hills behind, 16 for the sky. A
// generated land's art alone has 96, which would leave the hills white and the
// sky in the land's colours.
inline constexpr std::uint16_t MOST_LANDSCAPE_COLOURS = 65;

struct LandscapeRequest {
    LandscapeShape shape = LandscapeShape::SINGLE_ISLAND;
    // Multiples of 8, at least 640 x 256 and at most MOST_LANDSCAPE_SIDE.
    std::uint16_t width = RANDOM_TERRAIN_WIDTH;
    std::uint16_t height = RANDOM_TERRAIN_HEIGHT;
    std::uint32_t seed = 0;
    std::uint32_t object_seed = 0;
    // As a generated map's: the more land there is than 1920 x 696, the more
    // bridges and objects a percent gives.
    std::int32_t objects_percent = 0;
    std::int32_t bridges_percent = 0;
    // Where the outline is refused (OUTLINE_OVERFLOW), well past what the
    // largest landscape takes; a test lowers it to reach the refusal.
    std::size_t outline_capacity = 0x10000;

    friend bool operator==(const LandscapeRequest&, const LandscapeRequest&) = default;
};

// The land's picture and its palette, on the theme whose Level.dir (in
// DATA\Level\<theme>) `level` is, of MOST_LANDSCAPE_COLOURS or fewer; its header is left
// for the caller. PICTURE_INVALID for a size outside LandscapeRequest's.
[[nodiscard]] std::expected<MapPicture, LandBuildFailure> draw_landscape(const LandscapeRequest& request,
                                                                         const DirArchive& level);

}  // namespace wh::assets
