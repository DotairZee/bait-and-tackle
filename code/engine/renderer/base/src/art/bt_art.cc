// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/art/bt_art.hh>

#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/assets/sprites/sprite.hh>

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
    BtSpriteFile{.id = BtSprite::LASER, .name = "laser.spr"},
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

    read_icon(panel.bench, BENCH_ICON);

    return {};
}

}  // namespace wh::renderer
