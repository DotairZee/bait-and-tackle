// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/picture_enlarger.hh>

#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/renderer/raster/indexed_surface.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

namespace {

using wh::assets::PaletteRegistry;
using wh::game::PictureEnlarger;
using wh::renderer::IndexedSurface;

constexpr std::int32_t HALF_AGAIN = 24;

// Black, white and the grey between them, from index 1.
struct Greys {
    Greys()
        : black(bank.index_byte({.red = 0, .green = 0, .blue = 0}))
        , white(bank.index_byte({.red = 255, .green = 255, .blue = 255}))
        , grey(bank.index_byte({.red = 128, .green = 128, .blue = 128})) {}

    PaletteRegistry bank{1, 10};
    std::uint8_t black;
    std::uint8_t white;
    std::uint8_t grey;
};

// Two pixels side by side.
IndexedSurface pair_of(std::uint8_t left, std::uint8_t right) {
    IndexedSurface surface(2, 1);
    surface.put_pixel(0, 0, left);
    surface.put_pixel(1, 0, right);
    return surface;
}

}  // namespace

TEST_CASE("a picture half as large again mixes the pixel between two into the colour between them", "[game]") {
    const Greys greys;
    IndexedSurface drawn(4, 2);
    PictureEnlarger(&greys.bank).draw(pair_of(greys.black, greys.white), 2, 1, HALF_AGAIN, drawn);
    CHECK(PictureEnlarger::side(2, HALF_AGAIN) == 3);
    CHECK(drawn.at(0, 0) == greys.black);
    CHECK(drawn.at(1, 0) == greys.grey);
    CHECK(drawn.at(2, 0) == greys.white);
    // Past its three pixels, and under its one row, nothing is drawn.
    CHECK(drawn.at(3, 0) == 0);
    CHECK(drawn.at(0, 1) == 0);
}

TEST_CASE("a picture twice as large has each pixel four times, unmixed", "[game]") {
    const Greys greys;
    IndexedSurface drawn(4, 2);
    PictureEnlarger(&greys.bank).draw(pair_of(greys.black, greys.white), 2, 1, 2 * PictureEnlarger::WHOLE, drawn);
    for (std::int32_t y = 0; y < 2; ++y) {
        for (std::int32_t x = 0; x < 4; ++x) {
            CHECK(drawn.at(x, y) == (x < 2 ? greys.black : greys.white));
        }
    }
}

TEST_CASE("a colour that isn't the bank's never mixes: the pixel is the one it covers the most of", "[game]") {
    const Greys greys;
    constexpr std::uint8_t NOT_THE_BANKS = 200;
    // A quarter as large again, the second pixel covers a quarter of the
    // first and three quarters of the second.
    constexpr std::int32_t QUARTER_AGAIN = 20;
    IndexedSurface drawn(2, 1);
    PictureEnlarger(&greys.bank).draw(pair_of(NOT_THE_BANKS, greys.white), 2, 1, QUARTER_AGAIN, drawn);
    CHECK(drawn.at(0, 0) == NOT_THE_BANKS);
    CHECK(drawn.at(1, 0) == greys.white);

    // Without a bank none do.
    PictureEnlarger(nullptr).draw(pair_of(greys.black, greys.white), 2, 1, QUARTER_AGAIN, drawn);
    CHECK(drawn.at(0, 0) == greys.black);
    CHECK(drawn.at(1, 0) == greys.white);
}

TEST_CASE("a picture larger than what it is drawn on is cut to it", "[game]") {
    const Greys greys;
    IndexedSurface drawn(1, 1);
    PictureEnlarger(&greys.bank).draw(pair_of(greys.white, greys.black), 2, 1, HALF_AGAIN, drawn);
    CHECK(drawn.at(0, 0) == greys.white);
}
