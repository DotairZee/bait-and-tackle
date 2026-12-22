// SPDX-License-Identifier: GPL-3.0-or-later
// The outlines of a landscape's shape, for the generator to roughen and
// fill. Private to wh-assets.
#pragma once

#include <landgen/outline.hh>

#include <wh/assets/landgen/landscape.hh>

#include <cstdint>
#include <vector>

namespace wh::assets::landgen {

struct LandscapePaths {
    std::vector<OutlinePath> paths;
    // The tunnels cut out of the land once it is filled.
    std::vector<OutlinePath> tunnels;
    // How much of the seed's own roughness the outline takes, in percent.
    std::int32_t roughness = 100;
    // Whether the map's right half is its left half's mirror image.
    bool mirrored = false;
};

// `shape` on a map of `width` x `height`. WA.exe's own are its presets, scaled
// to the map, with tunnels through a tall island's land for its worms to stand
// in; where the others put their land comes from `seed`.
[[nodiscard]] LandscapePaths landscape_paths(LandscapeShape shape, std::int32_t width, std::int32_t height,
                                             std::uint32_t seed);

}  // namespace wh::assets::landgen
