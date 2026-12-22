// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/schemes/bt_weapons.hh>

#include <resources/bt_files.hh>

#include <wh/assets/dir_archive.hh>
#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/bt_art.hh>
#include <wh/renderer/art/hud_art.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>

namespace wh::game {

namespace {

// By ids::bt_weapon_index.
constexpr std::array<std::string_view, ids::BT_WEAPON_COUNT> BT_WEAPON_NAMES{
    "Homing Cluster",
    "Homing Air Strike",
    "Cloned Sheep",
    "Boomerang",
    "Sticky Grenade",
    "Sentry Gun",
    "Buffalo of Lies",
    "Black Hole Grenade",
    "Bunker Buster",
    "Super Bunker Buster",
    "Gas Pump",
    "Poison Strike",
    "Ferrets",
    "Termites",
    "Gas Grenade",
    "OMG Strike",
    "Worship",
    "Electromagnet",
    "Dodgy Phone Battery",
    "Unwanted Present",
    "Marked for Death",
    "Steal",
    "Lightning Strike",
    "Emergency Teleport",
};

constexpr std::uint8_t OPAQUE = 0xFF;
constexpr std::size_t RGBA = 4;
// The 8-bit picture's colours each take an index of a registry of their own,
// past index 0, which the search skips.
constexpr std::uint8_t FIRST_INDEX = 1;
constexpr std::uint8_t LAST_INDEX = 0xFF;
constexpr std::uint8_t EIGHT_BITS = 8;
// The black behind an icon, which the match's panel shows and a tile sees
// through.
constexpr assets::Rgb BEHIND{.red = 0, .green = 0, .blue = 0};

std::optional<MenuIcon> icon_of(const assets::DirArchive& bt, std::string_view name) {
    const auto entry = bt.find(std::format("hi\\{}.img", name));
    if (!entry) {
        return std::nullopt;
    }

    const auto record = bt.record(*entry);
    if (!record) {
        return std::nullopt;
    }

    assets::PaletteRegistry colours(FIRST_INDEX, LAST_INDEX);
    const auto read = assets::read_image(*record, colours, assets::PixelAlignment::DWORD);
    if (!read || read->image.bits_per_pixel != EIGHT_BITS) {
        return std::nullopt;
    }

    const assets::Image& image = read->image;
    MenuIcon icon{.width = image.width, .height = image.height, .rgba = {}};
    icon.rgba.reserve(static_cast<std::size_t>(image.width) * image.height * RGBA);
    for (std::int32_t y = 0; y < image.height; ++y) {
        for (std::int32_t x = 0; x < image.width; ++x) {
            const std::uint8_t index = image.pixel(x, y);
            if (index == 0) {
                icon.rgba.insert(icon.rgba.end(), RGBA, std::uint8_t{0});
                continue;
            }

            const assets::Rgb colour = colours.colour(index);
            if (colour == BEHIND) {
                icon.rgba.insert(icon.rgba.end(), RGBA, std::uint8_t{0});
                continue;
            }

            icon.rgba.insert(icon.rgba.end(), {colour.red, colour.green, colour.blue, OPAQUE});
        }
    }

    return icon;
}

}  // namespace

std::string_view bt_weapon_name(ids::Weapon weapon) {
    return ids::bt_weapon(weapon) ? BT_WEAPON_NAMES[ids::bt_weapon_index(weapon)] : std::string_view{};
}

BtWeaponIcons bt_weapon_icons(const assets::DirArchive& bt) {
    BtWeaponIcons icons{};
    for (const renderer::WeaponIcon& named : renderer::bt_weapon_icons()) {
        icons.at(ids::bt_weapon_index(named.kind)) = icon_of(bt, named.name);
    }

    return icons;
}

BtWeaponIcons bt_weapon_icons() {
    const auto bt = open_bt_files();
    return bt ? bt_weapon_icons(*bt) : BtWeaponIcons{};
}

}  // namespace wh::game
