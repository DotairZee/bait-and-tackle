// SPDX-License-Identifier: GPL-3.0-or-later
// wh::ids::BtSprite -- the sprites Bait & Tackle's own weapons draw with,
// from its bt.dir, and a worm's poses with one of them in its hand. They take
// the ids past the game's last (696), so a Bait & Tackle match registers them
// beside the game's own; a WA match has none of them.
#pragma once

#include <wh/ids/sprite_ids.hh>
#include <wh/ids/teams.hh>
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
    BUNKER_BUSTER = 707,        // falling and drilling
    SUPER_BUNKER_BUSTER = 708,  // the same
    POISON_CANISTER = 709,      // falling
    FERRET = 710,               // running
    TERMITE = 711,              // digging
    GAS_GRENADE = 712,          // spinning in flight
    LASER = 713,                // a stretch of the beam from above
    TOTEM = 714,                // Worship's, falling and standing
    MAGNET_ATTRACT = 715,       // an Electromagnet that draws metal
    MAGNET_REPEL = 716,         // one that pushes it away
    PHONE_BATTERY = 717,        // spinning in flight
    PHONE_BATTERY_LIVE = 718,   // at rest, shorted out
    SPARK = 719,                // a piece of its shock's way to a worm
    LIGHTNING_BOLT = 720,       // a stretch of the bolt
    PRESENT = 721,              // tumbling down
    PRESENT_TICKING = 722,      // at rest
    DEATH_MARK = 723,           // over a marked worm
    // A crate of parts, which only a match with crafting on drops.
    PARTS_CRATE = 724,            // standing or falling
    PARTS_CRATE_PARACHUTE = 725,  // swinging under its parachute
};

inline constexpr std::uint16_t FIRST_BT_SPRITE = 697;
inline constexpr std::uint16_t LAST_BT_SPRITE = 725;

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
    HeldPose{.weapon = Weapon::GAS_GRENADE,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 8 * HELD_STANCES},
    HeldPose{.weapon = Weapon::FERRETS, .draw = Sprite::WCOWLNK, .first = FIRST_HELD_SPRITE + 10 * HELD_STANCES},
    HeldPose{.weapon = Weapon::TERMITES, .draw = Sprite::WCOWLNK, .first = FIRST_HELD_SPRITE + 11 * HELD_STANCES},
    HeldPose{.weapon = Weapon::GAS_PUMP,
             .draw = Sprite::WFLMLNK,
             .aim = Sprite::WFLM,
             .first = FIRST_HELD_SPRITE + 12 * HELD_STANCES},
    HeldPose{.weapon = Weapon::WORSHIP, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 14 * HELD_STANCES},
    HeldPose{.weapon = Weapon::ELECTROMAGNET, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 15 * HELD_STANCES},
    HeldPose{
        .weapon = Weapon::UNWANTED_PRESENT, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 16 * HELD_STANCES},
    HeldPose{.weapon = Weapon::PHONE_BATTERY,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 17 * HELD_STANCES},
};

inline constexpr std::uint16_t LAST_HELD_SPRITE = FIRST_HELD_SPRITE + 19 * HELD_STANCES - 1;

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

// The sprites the game has one of for each of its six team colours, by their
// first; a Bait & Tackle match with an added colour has theirs after the held
// poses, the four of each family together.
inline constexpr std::array TEAM_SPRITES{Sprite::CRSHAIRR, Sprite::ARROWDNR, Sprite::ARROWSDR, Sprite::CURSORR,
                                         Sprite::MARKERR};
inline constexpr std::uint16_t FIRST_ADDED_TEAM_SPRITE = LAST_HELD_SPRITE + 1;

[[nodiscard]] constexpr std::uint16_t added_team_sprite(std::size_t family, std::size_t added) {
    return static_cast<std::uint16_t>(FIRST_ADDED_TEAM_SPRITE + family * ADDED_TEAM_COLOURS + added);
}

// The sprite of a family for a team of `colour`.
[[nodiscard]] constexpr std::uint32_t team_sprite(Sprite first, std::int32_t colour) {
    if (added_colour(colour)) {
        for (std::size_t family = 0; family < TEAM_SPRITES.size(); ++family) {
            if (TEAM_SPRITES[family] == first) {
                return added_team_sprite(family, static_cast<std::size_t>(colour) - WA_TEAM_COLOURS);
            }
        }
    }

    return std::uint32_t{std::to_underlying(first)} + static_cast<std::uint32_t>(colour);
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
    case std::to_underlying(BtSprite::GAS_GRENADE):
    case std::to_underlying(BtSprite::PHONE_BATTERY):
        return std::to_underlying(Sprite::GRENADE);
    case std::to_underlying(BtSprite::SENTRY):
    case std::to_underlying(BtSprite::TOTEM):
    case std::to_underlying(BtSprite::MAGNET_ATTRACT):
    case std::to_underlying(BtSprite::PRESENT):
        return std::to_underlying(Sprite::DYNAMITE);
    case std::to_underlying(BtSprite::BUFFALO):
    case std::to_underlying(BtSprite::FERRET):
    case std::to_underlying(BtSprite::TERMITE):
        return std::to_underlying(Sprite::COWWALK);
    default:
        return sprite;
    }
}

}  // namespace wh::ids
