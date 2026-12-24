// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/art/bt_art.hh>

#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/assets/sprites/sprite.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <utility>

namespace wh::renderer {

namespace {

using ids::BtSprite;
using ids::Weapon;

constexpr std::array BT_SPRITE_FILES{
    BtSpriteFile{.id = BtSprite::BOOMERANG, .name = "boomerang.spr"},
    BtSpriteFile{.id = BtSprite::BOOMERANG_LANDED, .name = "boomerang-landed.spr"},
    BtSpriteFile{.id = BtSprite::STICKY, .name = "sticky.spr"},
    BtSpriteFile{.id = BtSprite::STICKY_STUCK, .name = "sticky-stuck.spr"},
    BtSpriteFile{.id = BtSprite::SENTRY, .name = "sentry.spr"},
    BtSpriteFile{.id = BtSprite::SENTRY_FIRE, .name = "sentry-fire.spr"},
    BtSpriteFile{.id = BtSprite::SENTRY_BROKEN, .name = "sentry-broken.spr"},
    BtSpriteFile{.id = BtSprite::BLACK_HOLE, .name = "black-hole.spr"},
    BtSpriteFile{.id = BtSprite::VORTEX, .name = "vortex.spr"},
    BtSpriteFile{.id = BtSprite::BUFFALO, .name = "buffalo.spr"},
    BtSpriteFile{.id = BtSprite::BUNKER_BUSTER, .name = "bunker-buster.spr"},
    BtSpriteFile{.id = BtSprite::SUPER_BUNKER_BUSTER, .name = "super-bunker-buster.spr"},
    BtSpriteFile{.id = BtSprite::POISON_CANISTER, .name = "poison-canister.spr"},
    BtSpriteFile{.id = BtSprite::FERRET, .name = "ferret.spr"},
    BtSpriteFile{.id = BtSprite::TERMITE, .name = "termite.spr"},
    BtSpriteFile{.id = BtSprite::GAS_GRENADE, .name = "gas-grenade.spr"},
    BtSpriteFile{.id = BtSprite::SATELLITE, .name = "satellite.spr"},
    BtSpriteFile{.id = BtSprite::TOTEM, .name = "totem.spr"},
    BtSpriteFile{.id = BtSprite::MAGNET_ATTRACT, .name = "magnet-attract.spr"},
    BtSpriteFile{.id = BtSprite::MAGNET_REPEL, .name = "magnet-repel.spr"},
    BtSpriteFile{.id = BtSprite::PHONE_BATTERY, .name = "phone-battery.spr"},
    BtSpriteFile{.id = BtSprite::PHONE_BATTERY_LIVE, .name = "phone-battery-live.spr"},
    BtSpriteFile{.id = BtSprite::SPARK, .name = "spark.spr"},
    BtSpriteFile{.id = BtSprite::LIGHTNING_BOLT, .name = "lightning-bolt.spr"},
    BtSpriteFile{.id = BtSprite::PRESENT, .name = "present.spr"},
    BtSpriteFile{.id = BtSprite::PRESENT_TICKING, .name = "present-ticking.spr"},
    BtSpriteFile{.id = BtSprite::DEATH_MARK, .name = "death-mark.spr"},
    BtSpriteFile{.id = BtSprite::PARTS_CRATE, .name = "parts-crate.spr"},
    BtSpriteFile{.id = BtSprite::PARTS_CRATE_PARACHUTE, .name = "parts-crate-parachute.spr"},
    BtSpriteFile{.id = BtSprite::ROPE_SHEEP, .name = "rope-sheep.spr"},
    BtSpriteFile{.id = BtSprite::MOLE_GRENADE, .name = "mole-grenade.spr"},
    BtSpriteFile{.id = BtSprite::MOLE_BIT, .name = "mole-bit.spr"},
    BtSpriteFile{.id = BtSprite::MEGA_SHELL, .name = "mega-mortar-shell.spr"},
    BtSpriteFile{.id = BtSprite::WHOOPSIE, .name = "whoopsie-spin.spr"},
    BtSpriteFile{.id = BtSprite::WINGED_MONKEY, .name = "winged-monkey.spr"},
    BtSpriteFile{.id = BtSprite::PARATROOPER, .name = "paratrooper.spr"},
    BtSpriteFile{.id = BtSprite::DIVE_COW, .name = "dive-cow.spr"},
    BtSpriteFile{.id = BtSprite::TELEPORT_BOLT, .name = "teleport-bolt.spr"},
    BtSpriteFile{.id = BtSprite::BUBBLE_SHIELD, .name = "bubble-shield.spr"},
    BtSpriteFile{.id = BtSprite::STARS, .name = "stars.spr"},
    BtSpriteFile{.id = BtSprite::CHARM_GOOD, .name = "charm-good.spr"},
    BtSpriteFile{.id = BtSprite::CHARM_EVIL, .name = "charm-evil.spr"},
    BtSpriteFile{.id = BtSprite::EQUALISER_BEAM, .name = "equaliser-beam.spr"},
    BtSpriteFile{.id = BtSprite::FLARE, .name = "flare.spr"},
    BtSpriteFile{.id = BtSprite::FLARE_SPIN, .name = "flare-spin.spr"},
    BtSpriteFile{.id = BtSprite::DRONE, .name = "drone.spr"},
    BtSpriteFile{.id = BtSprite::LUZI_SPARK, .name = "luzi-spark.spr"},
    BtSpriteFile{.id = BtSprite::LICK_CORD, .name = "lick-cord.spr"},
    BtSpriteFile{.id = BtSprite::STINGER_TIP, .name = "stinger-tip.spr"},
    BtSpriteFile{.id = BtSprite::STINGER_CORD, .name = "stinger-cord.spr"},
    BtSpriteFile{.id = BtSprite::W1_ROCKET, .name = "w1-rocket.spr"},
    BtSpriteFile{.id = BtSprite::SUBMARINE, .name = "submarine.spr"},
    BtSpriteFile{.id = BtSprite::CANNED_HEAT, .name = "canned-heat.spr"},
    BtSpriteFile{.id = BtSprite::COMET, .name = "comet.spr"},
    BtSpriteFile{.id = BtSprite::DICE, .name = "dice-spin.spr"},
    BtSpriteFile{.id = BtSprite::DICE_FACE, .name = "dice-face.spr"},
    BtSpriteFile{.id = BtSprite::CRACKER, .name = "cracker.spr"},
    BtSpriteFile{.id = BtSprite::VOODOO_DOLL, .name = "voodoo-doll.spr"},
    BtSpriteFile{.id = BtSprite::EMP_GRENADE, .name = "emp-grenade.spr"},
    BtSpriteFile{.id = BtSprite::EMP_BLAST, .name = "emp-blast.spr"},
    BtSpriteFile{.id = BtSprite::VIRUS_PUFF, .name = "virus-puff.spr"},
    BtSpriteFile{.id = BtSprite::ELECTRIC_SHEEP, .name = "electric-sheep.spr"},
    BtSpriteFile{.id = BtSprite::LUZI_BOLT, .name = "luzi-bolt.spr"},
    BtSpriteFile{.id = BtSprite::PUNCH_STAR, .name = "punch-star.spr"},
    BtSpriteFile{.id = BtSprite::SATELLITE_CHARGE, .name = "satellite-charge.spr"},
    BtSpriteFile{.id = BtSprite::DRONE_FALLING, .name = "drone-falling.spr"},
    BtSpriteFile{.id = BtSprite::LICK_BALL, .name = "lick-ball.spr"},
    BtSpriteFile{.id = BtSprite::STINGER_SET, .name = "stinger-set.spr"},
    BtSpriteFile{.id = BtSprite::STINGER_STRIKE, .name = "stinger-strike.spr"},
    BtSpriteFile{.id = BtSprite::DIRT, .name = "dirt.spr"},
    BtSpriteFile{.id = BtSprite::TANK_BODY, .name = "tank-body.spr"},
    BtSpriteFile{.id = BtSprite::TANK_GUN, .name = "tank-gun.spr"},
    BtSpriteFile{.id = BtSprite::TANK_SHELL, .name = "tank-shell.spr"},
    BtSpriteFile{.id = BtSprite::HELICOPTER, .name = "helicopter.spr"},
    BtSpriteFile{.id = BtSprite::HELICOPTER_PARKED, .name = "helicopter-parked.spr"},
    BtSpriteFile{.id = BtSprite::HELICOPTER_GUN, .name = "helicopter-gun.spr"},
    BtSpriteFile{.id = BtSprite::MUZZLE_FLASH, .name = "muzzle-flash.spr"},
    BtSpriteFile{.id = BtSprite::VEHICLE_PARACHUTE, .name = "vehicle-parachute.spr"},
    BtSpriteFile{.id = BtSprite::MECH_WALK, .name = "mech-walk.spr"},
    BtSpriteFile{.id = BtSprite::MECH_STAND, .name = "mech-stand.spr"},
    BtSpriteFile{.id = BtSprite::MECH_SLAM, .name = "mech-slam.spr"},
    BtSpriteFile{.id = BtSprite::MECH_JUMP, .name = "mech-jump.spr"},
    BtSpriteFile{.id = BtSprite::MECH_POUND, .name = "mech-pound.spr"},
    BtSpriteFile{.id = BtSprite::DRILL_BOAT, .name = "drill-boat.spr"},
    BtSpriteFile{.id = BtSprite::BOAT_DRILL, .name = "boat-drill.spr"},
    BtSpriteFile{.id = BtSprite::ROCKET_CAR, .name = "rocket-car.spr"},
    BtSpriteFile{.id = BtSprite::ROCKET_CAR_BOOST, .name = "rocket-car-boost.spr"},
    BtSpriteFile{.id = BtSprite::ROCKET_CAR_FLIP, .name = "rocket-car-flip.spr"},
    BtSpriteFile{.id = BtSprite::MACHINE_GUN_STAND, .name = "machine-gun-stand.spr"},
    BtSpriteFile{.id = BtSprite::MACHINE_GUN_BARREL, .name = "machine-gun-barrel.spr"},
    BtSpriteFile{.id = BtSprite::SNIPER_STAND, .name = "sniper-stand.spr"},
    BtSpriteFile{.id = BtSprite::SNIPER_BARREL, .name = "sniper-barrel.spr"},
    BtSpriteFile{.id = BtSprite::MORTAR_STAND, .name = "mortar-stand.spr"},
    BtSpriteFile{.id = BtSprite::MORTAR_BARREL, .name = "mortar-barrel.spr"},
    BtSpriteFile{.id = BtSprite::FLAMETHROWER_STAND, .name = "flamethrower-stand.spr"},
    BtSpriteFile{.id = BtSprite::FLAMETHROWER_BARREL, .name = "flamethrower-barrel.spr"},
    BtSpriteFile{.id = BtSprite::DUBSTEP_STAND, .name = "dubstep-stand.spr"},
    BtSpriteFile{.id = BtSprite::DUBSTEP_BARREL, .name = "dubstep-barrel.spr"},
    BtSpriteFile{.id = BtSprite::DUB_WAVE, .name = "dub-wave.spr"},
    BtSpriteFile{.id = BtSprite::MORTAR_BOMB, .name = "mortar-bomb.spr"},
    BtSpriteFile{.id = BtSprite::MACHINE_GUN_RAIL, .name = "machine-gun-rail.spr"},
    BtSpriteFile{.id = BtSprite::SNIPER_RAIL, .name = "sniper-rail.spr"},
    BtSpriteFile{.id = BtSprite::MORTAR_RAIL, .name = "mortar-rail.spr"},
    BtSpriteFile{.id = BtSprite::FLAMETHROWER_RAIL, .name = "flamethrower-rail.spr"},
    BtSpriteFile{.id = BtSprite::DUBSTEP_RAIL, .name = "dubstep-rail.spr"},
};

constexpr std::array BT_WEAPON_ICONS{
    WeaponIcon{.kind = Weapon::HOMING_CLUSTER_BOMB, .name = "homingcluster"},
    WeaponIcon{.kind = Weapon::HOMING_AIR_STRIKE, .name = "homingairstrike"},
    WeaponIcon{.kind = Weapon::CLONED_SHEEP, .name = "clonedsheep"},
    WeaponIcon{.kind = Weapon::BOOMERANG, .name = "boomerang"},
    WeaponIcon{.kind = Weapon::STICKY_GRENADE, .name = "stickygrenade"},
    WeaponIcon{.kind = Weapon::SENTRY_GUN, .name = "sentrygun"},
    WeaponIcon{.kind = Weapon::BUFFALO_OF_LIES, .name = "buffalooflies"},
    WeaponIcon{.kind = Weapon::BLACK_HOLE_GRENADE, .name = "blackhole"},
    WeaponIcon{.kind = Weapon::BUNKER_BUSTER, .name = "bunkerbuster"},
    WeaponIcon{.kind = Weapon::SUPER_BUNKER_BUSTER, .name = "superbunkerbuster"},
    WeaponIcon{.kind = Weapon::GAS_PUMP, .name = "gaspump"},
    WeaponIcon{.kind = Weapon::POISON_STRIKE, .name = "poisonstrike"},
    WeaponIcon{.kind = Weapon::FERRETS, .name = "ferrets"},
    WeaponIcon{.kind = Weapon::TERMITES, .name = "termites"},
    WeaponIcon{.kind = Weapon::GAS_GRENADE, .name = "gasgrenade"},
    WeaponIcon{.kind = Weapon::OMG_STRIKE, .name = "omgstrike"},
    WeaponIcon{.kind = Weapon::WORSHIP, .name = "worship"},
    WeaponIcon{.kind = Weapon::ELECTROMAGNET, .name = "electromagnet"},
    WeaponIcon{.kind = Weapon::PHONE_BATTERY, .name = "phonebattery"},
    WeaponIcon{.kind = Weapon::UNWANTED_PRESENT, .name = "unwantedpresent"},
    WeaponIcon{.kind = Weapon::MARKED_FOR_DEATH, .name = "markedfordeath"},
    WeaponIcon{.kind = Weapon::STEAL, .name = "steal"},
    WeaponIcon{.kind = Weapon::LIGHTNING_STRIKE, .name = "lightningstrike"},
    WeaponIcon{.kind = Weapon::EMERGENCY_TELEPORT, .name = "emergencyteleport"},
    WeaponIcon{.kind = Weapon::SHEEP_ON_A_ROPE, .name = "ropesheep"},
    WeaponIcon{.kind = Weapon::MOLE_GRENADE, .name = "molegrenade"},
    WeaponIcon{.kind = Weapon::CHAINSAW, .name = "chainsaw"},
    WeaponIcon{.kind = Weapon::MEGA_MORTAR, .name = "megamortar"},
    WeaponIcon{.kind = Weapon::WHOOPSIE_CUSHION, .name = "whoopsie"},
    WeaponIcon{.kind = Weapon::WINGED_MONKEY, .name = "wingedmonkey"},
    WeaponIcon{.kind = Weapon::BOGGY_B, .name = "boggyb"},
    WeaponIcon{.kind = Weapon::BOVINE_BLITZ, .name = "bovineblitz"},
    WeaponIcon{.kind = Weapon::TELEPORT_GUN, .name = "teleportgun"},
    WeaponIcon{.kind = Weapon::TELESWAP, .name = "teleswap"},
    WeaponIcon{.kind = Weapon::TELESHIELD, .name = "teleshield"},
    WeaponIcon{.kind = Weapon::KNOCK_OUT, .name = "knockout"},
    WeaponIcon{.kind = Weapon::CRATE_STRIKE, .name = "cratestrike"},
    WeaponIcon{.kind = Weapon::EQUALISER, .name = "equaliser"},
    WeaponIcon{.kind = Weapon::GRAVEDIGGER, .name = "gravedigger"},
    WeaponIcon{.kind = Weapon::WORM_CHARM, .name = "wormcharm"},
    WeaponIcon{.kind = Weapon::DRONE, .name = "drone"},
    WeaponIcon{.kind = Weapon::TASTY_WORM_LICK, .name = "wormlick"},
    WeaponIcon{.kind = Weapon::WORM_STINGER, .name = "wormstinger"},
    WeaponIcon{.kind = Weapon::W1_ROCKET, .name = "w1rocket"},
    WeaponIcon{.kind = Weapon::NORAS_VIRUS, .name = "norasvirus"},
    WeaponIcon{.kind = Weapon::CANNED_HEAT, .name = "cannedheat"},
    WeaponIcon{.kind = Weapon::HAILEYS_COMET, .name = "comet"},
    WeaponIcon{.kind = Weapon::DICE_BOMB, .name = "dicebomb"},
    WeaponIcon{.kind = Weapon::CRACKER_JACK, .name = "crackerjack"},
    WeaponIcon{.kind = Weapon::VOODOO_DOLL, .name = "voodoodoll"},
    WeaponIcon{.kind = Weapon::FLARE, .name = "flare"},
    WeaponIcon{.kind = Weapon::EMP_GRENADE, .name = "empgrenade"},
    WeaponIcon{.kind = Weapon::TRIPLE_BARREL_SHOTGUN, .name = "tripleshotgun"},
    WeaponIcon{.kind = Weapon::LASER_SHOTGUN, .name = "lasershotgun"},
    WeaponIcon{.kind = Weapon::MEGA_PUNCH, .name = "megapunch"},
    WeaponIcon{.kind = Weapon::ALLOY_BAT, .name = "alloybat"},
    WeaponIcon{.kind = Weapon::DOUBLE_PROD, .name = "doubleprod"},
    WeaponIcon{.kind = Weapon::FURIOUS_PROD, .name = "furiousprod"},
    WeaponIcon{.kind = Weapon::BAZOOKA_PIE, .name = "bazookapie"},
    WeaponIcon{.kind = Weapon::HOMING_CLUSTILE, .name = "homingclustile"},
    WeaponIcon{.kind = Weapon::CLUSTER_BOMB_MK2, .name = "clustermk2"},
    WeaponIcon{.kind = Weapon::DELAYED_CLUSTERS, .name = "delayedclusters"},
    WeaponIcon{.kind = Weapon::HOLY_MINE_GRENADE, .name = "holyminegrenade"},
    WeaponIcon{.kind = Weapon::POISONED_DYNAMITE, .name = "poisoneddynamite"},
    WeaponIcon{.kind = Weapon::BARBECUED_SHEEP, .name = "barbecuedsheep"},
    WeaponIcon{.kind = Weapon::SUPER_FLATULENCE_SHEEP, .name = "flatulencesheep"},
    WeaponIcon{.kind = Weapon::AGILE_OLD_LADY, .name = "agileoldlady"},
    WeaponIcon{.kind = Weapon::DEMON_STRIKE, .name = "demonstrike"},
    WeaponIcon{.kind = Weapon::STINKING_CARPET_BOMB, .name = "stinkingcarpet"},
    WeaponIcon{.kind = Weapon::FULL_BLOW_TORCH, .name = "fullblowtorch"},
    WeaponIcon{.kind = Weapon::SAFE_TELEPORT, .name = "safeteleport"},
    WeaponIcon{.kind = Weapon::WORMAGEDDON, .name = "wormageddon"},
    WeaponIcon{.kind = Weapon::TANK_GUN, .name = "tankgun"},
    WeaponIcon{.kind = Weapon::HELICOPTER_GUN, .name = "helicoptergun"},
    WeaponIcon{.kind = Weapon::MECH_SLAM, .name = "mechslam"},
    WeaponIcon{.kind = Weapon::BOAT_DRILL, .name = "boatdrill"},
    WeaponIcon{.kind = Weapon::ROCKET_FLIP, .name = "rocketflip"},
    WeaponIcon{.kind = Weapon::MOUNTED_MACHINE_GUN, .name = "machinegun"},
    WeaponIcon{.kind = Weapon::MOUNTED_SNIPER_RIFLE, .name = "sniperrifle"},
    WeaponIcon{.kind = Weapon::MOUNTED_MORTAR, .name = "mortargun"},
    WeaponIcon{.kind = Weapon::MOUNTED_FLAMETHROWER, .name = "flamethrowergun"},
    WeaponIcon{.kind = Weapon::DUBSTEP_GUN, .name = "dubstepgun"},
};

// Where both formats keep their colours.
constexpr std::size_t COLOUR_COUNT_AT = 10;
constexpr std::size_t COLOURS_AT = 12;
constexpr std::size_t RGB_BYTES = 3;

// The record of `name`, in the bank's colours; none when bt.dir lacks it.
std::optional<std::expected<std::vector<std::uint8_t>, assets::RecordError>> nearest_record(
    const assets::DirArchive& bt, std::string_view name, const assets::PaletteRegistry& bank) {
    const auto found = bt.find(name);
    if (!found) {
        return std::nullopt;
    }

    const auto record = bt.record(*found);
    if (!record) {
        return std::unexpected(record.error());
    }

    return nearest_colours(*record, bank);
}

std::optional<assets::Image> nearest_picture(const assets::DirArchive& bt, std::string_view name,
                                             assets::PaletteRegistry& bank) {
    const auto record = nearest_record(bt, name, bank);
    if (!record || !*record) {
        return std::nullopt;
    }

    auto read = assets::read_image(**record, bank, assets::PixelAlignment::DWORD);
    if (!read) {
        return std::nullopt;
    }

    return std::move(read->image);
}

}  // namespace

std::span<const BtSpriteFile> bt_sprite_files() { return BT_SPRITE_FILES; }

std::span<const WeaponIcon> bt_weapon_icons() { return BT_WEAPON_ICONS; }

std::vector<std::uint8_t> nearest_colours(std::span<const std::uint8_t> record, const assets::PaletteRegistry& bank) {
    std::vector<std::uint8_t> snapped(record.begin(), record.end());
    if (snapped.size() < COLOURS_AT) {
        return snapped;
    }

    const std::size_t count = snapped[COLOUR_COUNT_AT] | (std::size_t{snapped[COLOUR_COUNT_AT + 1]} << 8);
    for (std::size_t colour = 0; colour < count; ++colour) {
        const std::size_t at = COLOURS_AT + RGB_BYTES * colour;
        if (at + RGB_BYTES > snapped.size()) {
            break;
        }

        const auto nearest = bank.find_nearest({.red = snapped[at], .green = snapped[at + 1], .blue = snapped[at + 2]});
        if (!nearest) {
            continue;
        }

        const assets::Rgb chosen = bank.colour(nearest->index);
        snapped[at] = chosen.red;
        snapped[at + 1] = chosen.green;
        snapped[at + 2] = chosen.blue;
    }

    return snapped;
}

std::expected<void, SpriteLoadFailure> load_bt_art(const assets::DirArchive& bt, assets::PaletteRegistry& bank,
                                                   SpriteSet& sprites, PanelArt& panel) {
    for (const BtSpriteFile& file : BT_SPRITE_FILES) {
        const auto id = std::to_underlying(file.id);
        const auto record = nearest_record(bt, file.name, bank);
        if (!record) {
            continue;
        }

        if (!*record) {
            return std::unexpected(SpriteLoadFailure{.id = id, .error = record->error()});
        }

        auto sprite = assets::read_sprite(**record, bank);
        if (!sprite) {
            return std::unexpected(SpriteLoadFailure{.id = id, .error = sprite.error()});
        }

        auto decoded = StaticSprite::decode(std::move(*sprite), assets::FrameRounding::TRUNCATE);
        if (!decoded) {
            return std::unexpected(SpriteLoadFailure{.id = id, .error = decoded.error()});
        }

        if (auto added = sprites.add_static(id, std::move(*decoded)); !added) {
            return std::unexpected(SpriteLoadFailure{.id = id, .error = added.error()});
        }
    }

    const auto read_icon = [&bt, &bank](WeaponIconPictures& pictures, std::string_view name) {
        pictures.low = nearest_picture(bt, std::format("lo\\{}.img", name), bank);
        pictures.high = nearest_picture(bt, std::format("hi\\{}.img", name), bank);
    };
    for (const WeaponIcon& icon : BT_WEAPON_ICONS) {
        read_icon(panel.weapons.at(ids::weapon_index(icon.kind)), icon.name);
    }

    read_icon(panel.crafting.double_time, DOUBLE_TIME_ICON);
    read_icon(panel.crafting.crate_shower, CRATE_SHOWER_ICON);
    std::ranges::transform(PART_PICTURES, panel.parts.begin(), [&bt, &bank](std::string_view name) {
        return nearest_picture(bt, std::format("hi\\{}.img", name), bank);
    });

    return {};
}

}  // namespace wh::renderer
