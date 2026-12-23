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
#include <cstddef>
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
    SATELLITE = 713,            // the OMG Strike's
    TOTEM = 714,                // Worship's, falling and standing
    MAGNET_ATTRACT = 715,       // an Electromagnet that draws metal
    MAGNET_REPEL = 716,         // one that pushes it away
    PHONE_BATTERY = 717,        // spinning in flight
    PHONE_BATTERY_LIVE = 718,   // at rest, shorted out
    SPARK = 719,                // a piece of its shock's way to a worm
    LIGHTNING_BOLT = 720,       // a stretch of the bolt
    PRESENT = 721,              // tumbling down
    PRESENT_TICKING = 722,      // at rest
    DEATH_MARK = 723,           // the storm cloud over a marked worm
    // A crate of parts, which only a match with crafting on drops.
    PARTS_CRATE = 724,            // standing or falling
    PARTS_CRATE_PARACHUTE = 725,  // swinging under its parachute
    ROPE_SHEEP = 726,  // in its harness
    MOLE_GRENADE = 727,  // spinning in flight
    MOLE_BIT = 728,  // one of its digging pieces
    MEGA_SHELL = 729,  // the Mega Mortar's shell
    WHOOPSIE = 730,  // bouncing
    WINGED_MONKEY = 731,  // flying
    PARATROOPER = 732,  // Boggy B under his rotor
    DIVE_COW = 733,  // falling
    TELEPORT_BOLT = 734,  // the Teleport Gun's bolt
    BUBBLE_SHIELD = 735,  // round a shielded worm
    STARS = 736,  // over a worm knocked out
    CHARM_GOOD = 737,  // a lucky Worm Charm, falling and standing
    CHARM_EVIL = 738,  // an unlucky one
    EQUALISER_BEAM = 739,  // a stretch of the beam between two worms
    FLARE = 740,  // burning where it stands
    FLARE_SPIN = 741,  // spinning in flight, and Hailey's Comet's marker
    DRONE = 742,  // flying
    LUZI_SPARK = 743,  // where one of its bolts bounces
    LICK_CORD = 744,  // a piece of the Tasty Worm Lick's cord
    STINGER_TIP = 745,  // one of the Worm Stinger's, flying
    STINGER_CORD = 746,  // a piece of its cord
    W1_ROCKET = 747,  // falling
    SUBMARINE = 748,  // the W1's submarine
    CANNED_HEAT = 749,  // spinning in flight
    COMET = 750,  // falling
    DICE = 751,  // tumbling
    DICE_FACE = 752,  // at rest, a face a frame
    CRACKER = 753,  // snapped
    VOODOO_DOLL = 754,  // falling and standing
    EMP_GRENADE = 755,  // spinning in flight
    EMP_BLAST = 756,  // its pulse
    VIRUS_PUFF = 757,  // a drifting puff
    ELECTRIC_SHEEP = 758,  // walking
    LUZI_BOLT = 759,  // a piece of a Luzi's bolt: its glow, then its middle
    PUNCH_STAR = 760,  // where the Knock-Out's glove lands
    SATELLITE_CHARGE = 761,  // the same satellite, its lens brighter and brighter
    DRONE_FALLING = 762,  // tumbling and sparking
    LICK_BALL = 763,  // one of the Tasty Worm Lick's, and then swelling
    STINGER_SET = 764,  // a stinger in the land
    STINGER_STRIKE = 765,  // the same, stinging
    DIRT = 766,  // thrown up by the Gravedigger's spade
    // The vehicles and the mounted guns.
    TANK_BODY = 767,  // rolling
    TANK_GUN = 768,  // a turn of half a circle, from straight down to straight up, as every barrel below
    TANK_SHELL = 769,
    HELICOPTER = 770,  // banking, its rotor turning
    HELICOPTER_PARKED = 771,  // its rotor still
    HELICOPTER_GUN = 772,  // straight down
    MUZZLE_FLASH = 773,
    VEHICLE_PARACHUTE = 774,
    MECH_WALK = 775,
    MECH_STAND = 776,
    MECH_SLAM = 777,
    MECH_JUMP = 778,
    MECH_POUND = 779,
    DRILL_BOAT = 780,
    BOAT_DRILL = 781,  // turning, at each of the boat's leans
    ROCKET_CAR = 782,
    ROCKET_CAR_BOOST = 783,
    ROCKET_CAR_FLIP = 784,  // a sixteenth of a turn each
    MACHINE_GUN_STAND = 785,
    MACHINE_GUN_BARREL = 786,
    SNIPER_STAND = 787,
    SNIPER_BARREL = 788,
    MORTAR_STAND = 789,
    MORTAR_BARREL = 790,
    FLAMETHROWER_STAND = 791,
    FLAMETHROWER_BARREL = 792,
    DUBSTEP_STAND = 793,
    DUBSTEP_BARREL = 794,
    DUB_WAVE = 795,  // spreading
    MORTAR_BOMB = 796,
    // The mounted guns' hand rails, behind their worm.
    MACHINE_GUN_RAIL = 797,
    SNIPER_RAIL = 798,
    MORTAR_RAIL = 799,
    FLAMETHROWER_RAIL = 800,
    DUBSTEP_RAIL = 801,
};

inline constexpr std::uint16_t FIRST_BT_SPRITE = 697;
inline constexpr std::uint16_t LAST_BT_SPRITE = 801;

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
    HeldPose{.weapon = Weapon::MOLE_GRENADE,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 19 * HELD_STANCES},
    HeldPose{.weapon = Weapon::WHOOPSIE_CUSHION,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 21 * HELD_STANCES},
    HeldPose{.weapon = Weapon::HAILEYS_COMET,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 23 * HELD_STANCES},
    HeldPose{.weapon = Weapon::CANNED_HEAT,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 25 * HELD_STANCES},
    HeldPose{.weapon = Weapon::DICE_BOMB,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 27 * HELD_STANCES},
    HeldPose{.weapon = Weapon::VOODOO_DOLL,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 29 * HELD_STANCES},
    HeldPose{.weapon = Weapon::EMP_GRENADE,
             .draw = Sprite::WGRNLNK,
             .aim = Sprite::WTHRGRN,
             .first = FIRST_HELD_SPRITE + 31 * HELD_STANCES},
    HeldPose{.weapon = Weapon::WORM_CHARM, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 33 * HELD_STANCES},
    HeldPose{.weapon = Weapon::FLARE, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 34 * HELD_STANCES},
    HeldPose{.weapon = Weapon::DRONE, .draw = Sprite::WDYNLNK, .first = FIRST_HELD_SPRITE + 35 * HELD_STANCES},
};

inline constexpr std::uint16_t FIRST_OVERLAY_SPRITE = FIRST_HELD_SPRITE + 36 * HELD_STANCES;

// The guns, the Chainsaw and what a worm holds out at arm's length are drawn
// over another of the game's poses than the one they stand in for: the
// Handgun's, small enough to hide, for a bigger gun; the Prod's own finger;
// or a worm with nothing in its hand.
enum class PoseOrder : std::uint8_t {
    EACH,    // over each of the pose's frames
    LAST,    // all over its last
    BACK,    // over its frames from the last to the first
};

struct HeldOverlay {
    Weapon weapon = Weapon::NONE;
    Sprite pose = Sprite::WBAZLNK;  // the game's pose it stands in for
    Sprite under = Sprite::WHGNLNK;  // the one it is drawn over
    PoseOrder order = PoseOrder::EACH;
};

inline constexpr std::array HELD_OVERLAYS{
    HeldOverlay{.weapon = Weapon::TELEPORT_GUN, .pose = Sprite::WBAZLNK, .under = Sprite::WHGNLNK},
    HeldOverlay{.weapon = Weapon::TELEPORT_GUN, .pose = Sprite::WBAZ, .under = Sprite::WHANDG},
    HeldOverlay{.weapon = Weapon::WORM_STINGER, .pose = Sprite::WBAZLNK, .under = Sprite::WHGNLNK},
    HeldOverlay{.weapon = Weapon::WORM_STINGER, .pose = Sprite::WBAZ, .under = Sprite::WHANDG},
    HeldOverlay{.weapon = Weapon::TASTY_WORM_LICK, .pose = Sprite::WBAZLNK, .under = Sprite::WHGNLNK},
    HeldOverlay{.weapon = Weapon::TASTY_WORM_LICK, .pose = Sprite::WBAZ, .under = Sprite::WHANDG},
    HeldOverlay{.weapon = Weapon::CHAINSAW, .pose = Sprite::WAXELNK, .under = Sprite::WHGNLNK},
    HeldOverlay{
        .weapon = Weapon::CHAINSAW, .pose = Sprite::WAXELK2, .under = Sprite::WHGNLNK, .order = PoseOrder::LAST},
    HeldOverlay{
        .weapon = Weapon::CHAINSAW, .pose = Sprite::WAXESWN, .under = Sprite::WHGNLNK, .order = PoseOrder::LAST},
    HeldOverlay{
        .weapon = Weapon::CHAINSAW, .pose = Sprite::WAXEBAK, .under = Sprite::WHGNLNK, .order = PoseOrder::BACK},
    HeldOverlay{.weapon = Weapon::KNOCK_OUT, .pose = Sprite::WPRDLNK, .under = Sprite::WPRDLNK},
    HeldOverlay{.weapon = Weapon::KNOCK_OUT, .pose = Sprite::WPROD, .under = Sprite::WPROD},
    HeldOverlay{.weapon = Weapon::KNOCK_OUT, .pose = Sprite::WPRDBK2, .under = Sprite::WPRDBK2},
    HeldOverlay{.weapon = Weapon::GRAVEDIGGER, .pose = Sprite::WPRDLNK, .under = Sprite::WPRDLNK},
    HeldOverlay{.weapon = Weapon::GRAVEDIGGER, .pose = Sprite::WPROD, .under = Sprite::WPROD},
    HeldOverlay{.weapon = Weapon::GRAVEDIGGER, .pose = Sprite::WPRDBK2, .under = Sprite::WPRDBK2},
    HeldOverlay{.weapon = Weapon::CRACKER_JACK, .pose = Sprite::WPRDLNK, .under = Sprite::WPRDLNK},
    HeldOverlay{.weapon = Weapon::CRACKER_JACK, .pose = Sprite::WPROD, .under = Sprite::WPROD},
    HeldOverlay{.weapon = Weapon::CRACKER_JACK, .pose = Sprite::WPRDBK2, .under = Sprite::WPRDBK2},
    HeldOverlay{.weapon = Weapon::NORAS_VIRUS, .pose = Sprite::WPRDLNK, .under = Sprite::WPRDLNK},
    HeldOverlay{.weapon = Weapon::NORAS_VIRUS, .pose = Sprite::WPROD, .under = Sprite::WPROD},
    HeldOverlay{.weapon = Weapon::NORAS_VIRUS, .pose = Sprite::WPRDBK2, .under = Sprite::WPRDBK2},
    // The Uzi in a match that plays the Luzi, drawing it, aiming and firing.
    HeldOverlay{.weapon = Weapon::UZI, .pose = Sprite::WUZILNK, .under = Sprite::WHGNLNK},
    HeldOverlay{.weapon = Weapon::UZI, .pose = Sprite::WUZI, .under = Sprite::WHANDG},
    HeldOverlay{.weapon = Weapon::UZI, .pose = Sprite::WUZIF, .under = Sprite::WHANDG},
};

// The first of an overlay's three sprites.
[[nodiscard]] constexpr std::uint16_t overlay_sprite(std::size_t overlay) {
    return static_cast<std::uint16_t>(FIRST_OVERLAY_SPRITE + overlay * HELD_STANCES);
}

inline constexpr std::uint16_t LAST_HELD_SPRITE = static_cast<std::uint16_t>(overlay_sprite(HELD_OVERLAYS.size()) - 1);

// The sprite of a worm's pose `shown` with `weapon` in its hand: `shown`
// itself for a weapon of the game's own art, and for a pose with no weapon. The
// flags over the sprite's id stay: a weapon put away is its draw played back.
[[nodiscard]] constexpr std::uint32_t held_pose(std::uint32_t shown, Weapon weapon) {
    constexpr std::uint32_t ID_BITS = 0xFFFF;
    const std::uint32_t sprite = shown & ID_BITS;
    const std::uint32_t flags = shown & ~ID_BITS;
    for (const HeldPose& pose : HELD_POSES) {
        if (pose.weapon != weapon) {
            continue;
        }

        const std::uint32_t from_draw = sprite - std::uint32_t{std::to_underlying(pose.draw)};
        if (from_draw < HELD_STANCES) {
            return flags | (pose.first + from_draw);
        }

        const std::uint32_t from_aim = pose.aim ? sprite - std::uint32_t{std::to_underlying(*pose.aim)} : HELD_STANCES;
        if (from_aim < HELD_STANCES) {
            return flags | (std::uint32_t{pose.first} + HELD_STANCES + from_aim);
        }
    }

    for (std::size_t overlay = 0; overlay < HELD_OVERLAYS.size(); ++overlay) {
        const HeldOverlay& held = HELD_OVERLAYS[overlay];
        const std::uint32_t from_pose = sprite - std::uint32_t{std::to_underlying(held.pose)};
        if (held.weapon == weapon && from_pose < HELD_STANCES) {
            return flags | (overlay_sprite(overlay) + from_pose);
        }
    }

    return shown;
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
    case std::to_underlying(BtSprite::MOLE_GRENADE):
    case std::to_underlying(BtSprite::WHOOPSIE):
    case std::to_underlying(BtSprite::FLARE_SPIN):
    case std::to_underlying(BtSprite::CANNED_HEAT):
    case std::to_underlying(BtSprite::DICE):
    case std::to_underlying(BtSprite::VOODOO_DOLL):
    case std::to_underlying(BtSprite::EMP_GRENADE):
        return std::to_underlying(Sprite::GRENADE);
    case std::to_underlying(BtSprite::SENTRY):
    case std::to_underlying(BtSprite::TOTEM):
    case std::to_underlying(BtSprite::MAGNET_ATTRACT):
    case std::to_underlying(BtSprite::PRESENT):
    case std::to_underlying(BtSprite::CHARM_GOOD):
    case std::to_underlying(BtSprite::DRONE):
    case std::to_underlying(BtSprite::FLARE):
        return std::to_underlying(Sprite::DYNAMITE);
    case std::to_underlying(BtSprite::BUFFALO):
    case std::to_underlying(BtSprite::FERRET):
    case std::to_underlying(BtSprite::TERMITE):
        return std::to_underlying(Sprite::COWWALK);
    case std::to_underlying(BtSprite::ELECTRIC_SHEEP):
        return std::to_underlying(Sprite::SHEEPWLK);
    default:
        return sprite;
    }
}

}  // namespace wh::ids
