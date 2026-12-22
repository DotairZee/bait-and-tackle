// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/panel_icon.hh>

#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/game/menu/menu_icon.hh>

#include <cstddef>
#include <cstdint>

namespace wh::game {

namespace {

constexpr std::uint8_t OPAQUE = 0xFF;
constexpr std::size_t RGBA = 4;
constexpr assets::Rgb BEHIND{.red = 0, .green = 0, .blue = 0};

}  // namespace

MenuIcon icon_of(const assets::Image& image, const assets::PaletteRegistry& colours) {
    MenuIcon icon{.width = image.width, .height = image.height, .rgba = {}};
    icon.rgba.reserve(static_cast<std::size_t>(image.width) * image.height * RGBA);
    for (std::int32_t y = 0; y < image.height; ++y) {
        for (std::int32_t x = 0; x < image.width; ++x) {
            const std::uint8_t index = image.pixel(x, y);
            const assets::Rgb colour = index == 0 ? BEHIND : colours.colour(index);
            if (colour == BEHIND) {
                icon.rgba.insert(icon.rgba.end(), RGBA, std::uint8_t{0});
                continue;
            }

            icon.rgba.insert(icon.rgba.end(), {colour.red, colour.green, colour.blue, OPAQUE});
        }
    }

    return icon;
}

}  // namespace wh::game
