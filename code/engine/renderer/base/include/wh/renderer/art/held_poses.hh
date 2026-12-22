// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer's held poses: a worm drawing Bait & Tackle's own weapons and
// taking aim with them, each in its hand (ids::HELD_POSES).
//
// The game draws a worm with a weapon as one picture, the weapon in it, and
// every thrown or set down weapon over the same worm. So the worm without one
// is what its pictures with different weapons agree on, and a pixel each of
// them covers with its weapon is its neighbours'. Over it goes the kind from
// bt.dir, drawn for each of the pose's frames with room left for the hand in
// front of it. bt.dir holds nothing of the game's: the worm is the player's own
// files'. The guns, the Chainsaw and what is held out at arm's length go over
// one of the game's poses as it is (ids::HELD_OVERLAYS). The Gas Pump needs no
// strip: it is the Flame Thrower in the game's own
// poses, its reds turned green.
#pragma once

#include <wh/assets/dir_archive.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/sprites/sprite.hh>
#include <wh/renderer/art/match_sprites.hh>
#include <wh/renderer/driver/sprite_set.hh>

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace wh::renderer {

// A sprite's frames as whole pictures: `width` by `height` palette indices
// each, row after row, 0 where nothing is drawn.
struct PoseFrames {
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::vector<std::vector<std::uint8_t>> frames{};

    friend bool operator==(const PoseFrames&, const PoseFrames&) = default;
};

[[nodiscard]] PoseFrames pose_frames(const StaticSprite& sprite);

// A sprite of `pose`'s frames in the bank's colours, played as `like` is.
[[nodiscard]] std::expected<StaticSprite, SpriteLoadError> pose_sprite(const PoseFrames& pose, const StaticSprite& like,
                                                                       assets::PaletteRegistry& bank);

// The worm that `poses`, the same pose with different weapons, are drawn over,
// in the colours `worm`, by index, says are a worm's. Nothing when the poses
// differ in size or number of frames, or there are none.
[[nodiscard]] std::optional<PoseFrames> bare_pose(std::span<const PoseFrames> poses, std::span<const bool> worm);

// Registers a sprite for every one of ids::HELD_POSES and ids::HELD_OVERLAYS
// from the game's poses in `sprites` and bt.dir's strips (in held\): whether
// it did. It registers none where a pose or a strip is missing or doesn't fit,
// and the worms hold the weapons the kinds grew from.
[[nodiscard]] std::expected<bool, SpriteLoadFailure> load_held_poses(const assets::DirArchive& bt,
                                                                     assets::PaletteRegistry& bank, SpriteSet& sprites);

}  // namespace wh::renderer
