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

    for (const WeaponIcon& icon : BT_WEAPON_ICONS) {
        WeaponIconPictures& pictures = panel.weapons.at(ids::weapon_index(icon.kind));
        pictures.low = nearest_picture(bt, std::format("lo\\{}.img", icon.name), bank);
        pictures.high = nearest_picture(bt, std::format("hi\\{}.img", icon.name), bank);
    }

    return {};
}

}  // namespace wh::renderer
