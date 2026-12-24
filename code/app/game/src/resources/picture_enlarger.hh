// SPDX-License-Identifier: GPL-3.0-or-later
// wh::game::PictureEnlarger -- a picture of palette indices drawn larger, by
// any number of sixteenths from its own size up. Each pixel drawn mixes the
// colours it covers by how much of each, then takes the bank's colour nearest
// the mix, so a size between two whole ones keeps lines even and letters
// legible. At a whole size a pixel covers one colour alone, and the picture is
// the plain, sharp one.
#pragma once

#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/renderer/raster/indexed_surface.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace wh::game {

class PictureEnlarger {
public:
    // The size a picture has as it is, in the sixteenths it is drawn by.
    static constexpr std::int32_t WHOLE = 16;

    // Mixes in the colours of `bank`, as it has them now; without one no
    // colours mix, and each pixel is the one it covers the most of.
    explicit PictureEnlarger(const assets::PaletteRegistry* bank);

    // A side of `pixels`, drawn `sixteenths` as large.
    [[nodiscard]] static std::int32_t side(std::int32_t pixels, std::int32_t sixteenths);

    // The top left `width` by `height` pixels of `from`, `sixteenths` as
    // large (at least WHOLE), on the top left of `to`; what doesn't fit on
    // `to` is left off.
    void draw(const renderer::IndexedSurface& from, std::int32_t width, std::int32_t height, std::int32_t sixteenths,
              renderer::IndexedSurface& to);

private:
    // What one pixel drawn covers along a side: two of the picture's pixels,
    // the same one twice when it covers no other, and the first's share in
    // sixteenths.
    struct Cover {
        std::int32_t first = 0;
        std::int32_t second = 0;
        std::int32_t share = WHOLE;
    };

    [[nodiscard]] static std::vector<Cover> covers(std::int32_t pixels, std::int32_t sixteenths, std::int32_t most);
    [[nodiscard]] std::uint8_t mixed(const std::array<std::uint8_t, 4>& indices,
                                     const std::array<std::int32_t, 4>& weights);
    [[nodiscard]] std::uint8_t nearest(assets::Rgb colour);

    std::optional<assets::PaletteRegistry> bank_;
    // The bank's nearest to each colour asked for so far, by its top bits.
    std::vector<std::optional<std::uint8_t>> known_;
};

}  // namespace wh::game
