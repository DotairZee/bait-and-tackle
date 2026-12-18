// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::BtSprite -- the sprites Bait & Tackle's own weapons draw with,
// from its bt.dir. They take the ids past the game's last (696), so a
// Bait & Tackle match registers them beside the game's own; a WA match has
// none of them.
#pragma once

#include <wh/ids/sprite_ids.hh>

#include <cstdint>
#include <utility>

namespace wh::ids {

enum class BtSprite : std::uint16_t {
    BOOMERANG = 697,         // spinning in flight
    BOOMERANG_LANDED = 698,  // lying in the land
    STICKY = 699,            // spinning in flight
    STICKY_STUCK = 700,      // stuck to the land, its light blinking
    SENTRY = 701,            // standing guard, its gun turning
    SENTRY_FIRE = 702,       // a burst
    SENTRY_BROKEN = 703,     // switched off or taken down
    BLACK_HOLE = 704,        // the container in flight
    VORTEX = 705,            // the open vortex
    BUFFALO = 706,           // charging
};

inline constexpr std::uint16_t FIRST_BT_SPRITE = 697;
inline constexpr std::uint16_t LAST_BT_SPRITE = 706;

// The game's sprite a shot of this sprite is held and called out as: that of
// the weapon its own grew from (a worm throws the Boomerang as the Grenade).
// Any other sprite is its own.
[[nodiscard]] constexpr std::int32_t held_sprite(std::int32_t sprite) {
    switch (sprite) {
    case std::to_underlying(BtSprite::BOOMERANG):
    case std::to_underlying(BtSprite::STICKY):
    case std::to_underlying(BtSprite::BLACK_HOLE):
        return std::to_underlying(Sprite::GRENADE);
    case std::to_underlying(BtSprite::SENTRY):
        return std::to_underlying(Sprite::DYNAMITE);
    case std::to_underlying(BtSprite::BUFFALO):
        return std::to_underlying(Sprite::COWWALK);
    default:
        return sprite;
    }
}

}  // namespace wh::ids
