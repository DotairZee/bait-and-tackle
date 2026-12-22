// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::BtSprite -- the sprites Bait & Tackle's own weapons draw with,
// from its bt.dir, and a worm's poses with one of them in its hand. They take
// the ids past the game's last (696), so a Bait & Tackle match registers them
// beside the game's own; a WA match has none of them.
#pragma once

#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>

#include <array>
#include <cstdint>
#include <optional>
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

// A worm drawing one of the kinds with its own art, and taking aim with it if
// it is thrown: the game's own pose, the kind in its hand in place of the
// weapon it grew from. As the game's poses each is three sprites, on level
// ground, uphill and downhill, the aim's following the draw's.
struct HeldPose {
    Weapon weapon = Weapon::NONE;
    Sprite draw = Sprite::WGRNLNK;     // the game's pose, the first of its three
    std::optional<Sprite> aim{};       // the same, for a thrown weapon
    std::uint16_t first = 0;           // the draw's first sprite with the kind
};

inline constexpr std::uint16_t HELD_STANCES = 3;
inline constexpr std::uint16_t FIRST_HELD_SPRITE = LAST_BT_SPRITE + 1;

inline constexpr std::array HELD_POSES{
    HeldPose{.weapon = Weapon::BOOMERANG, .draw = Sprite::WGRNLNK, .aim = Sprite::WTHRGRN, .first = FIRST_HELD_SPRITE},
    HeldPose{.weapon = Weapon::STICKY_GRENADE,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 2 * HELD_STANCES},
    HeldPose{.weapon = Weapon::BLACK_HOLE_GRENADE,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 4 * HELD_STANCES},
    HeldPose{.weapon = Weapon::SENTRY_GUN, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 6 * HELD_STANCES},
    HeldPose{.weapon = Weapon::BUFFALO_OF_LIES, .draw = Sprite::WCOWLNK, .first = FIRST_HELD_SPRITE + 7 * HELD_STANCES},
};

inline constexpr std::uint16_t LAST_HELD_SPRITE = FIRST_HELD_SPRITE + 8 * HELD_STANCES - 1;

// The sprite of a worm's pose `sprite` with `weapon` in its hand: `sprite`
// itself for a weapon of the game's own art, and for a pose with no weapon.
[[nodiscard]] constexpr std::uint32_t held_pose(std::uint32_t sprite, Weapon weapon) {
    for (const HeldPose& pose : HELD_POSES) {
        if (pose.weapon != weapon) {
            continue;
        }

        const std::uint32_t from_draw = sprite - std::uint32_t{std::to_underlying(pose.draw)};
        if (from_draw < HELD_STANCES) {
            return pose.first + from_draw;
        }

        const std::uint32_t from_aim = pose.aim ? sprite - std::uint32_t{std::to_underlying(*pose.aim)} : HELD_STANCES;
        if (from_aim < HELD_STANCES) {
            return std::uint32_t{pose.first} + HELD_STANCES + from_aim;
        }
    }

    return sprite;
}

// The game's sprite a shot of this sprite is held and called out as: that of
// the weapon its own grew from (a worm throws the Boomerang as the Grenade; its
// drawing puts the Boomerang in its hand, held_pose).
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
