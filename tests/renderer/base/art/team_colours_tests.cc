// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer's added team colours: their entries of the UI palette, and the
// game's team pictures and fonts made again in them.
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/text/font.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/teams.hh>
#include <wh/renderer/art/match_fonts.hh>
#include <wh/renderer/art/team_colours.hh>
#include <wh/renderer/art/ui_palette.hh>
#include <wh/renderer/driver/sprite_set.hh>

#include <support/font_record.hh>
#include <support/sprite_record.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

using wh::assets::FrameRounding;
using wh::assets::PaletteRegistry;
using wh::assets::Rgb;
using wh::ids::Sprite;
using wh::renderer::ADDED_TEAM_RGB;
using wh::renderer::FontTable;
using wh::renderer::SpriteKind;
using wh::renderer::SpriteSet;
using wh::renderer::StaticSprite;
using wh::renderer::team_pixel;
using wh::renderer::UiPalette;
using wh::renderer::WA_UI_PALETTE_SIZE;
using wh::renderer::testing::font_record;
using wh::renderer::testing::sprite_record;

namespace {

constexpr std::array<Rgb, 6> TEAMS{
    {{255, 128, 128}, {160, 160, 255}, {128, 255, 128}, {255, 255, 128}, {255, 128, 255}, {128, 255, 255}}};
constexpr Rgb OUTLINE{.red = 10, .green = 10, .blue = 10};

Rgb half(Rgb colour) {
    return {.red = static_cast<std::uint8_t>(colour.red / 2),
            .green = static_cast<std::uint8_t>(colour.green / 2),
            .blue = static_cast<std::uint8_t>(colour.blue / 2)};
}

// A bank with the teams' colours, their halves, the outline, and the added
// colours with their halves.
struct Bank {
    PaletteRegistry colours{1, 200};
    UiPalette ui{};
    std::array<std::uint8_t, 6> whole{};
    std::array<std::uint8_t, 6> halves{};
    std::uint8_t outline = 0;

    Bank() {
        for (std::size_t team = 0; team < TEAMS.size(); ++team) {
            whole.at(team) = colours.find_or_add(TEAMS.at(team)).value();
            halves.at(team) = colours.find_or_add(half(TEAMS.at(team))).value();
            ui.at(team + 1) = whole.at(team);
        }

        outline = colours.find_or_add(OUTLINE).value();
        wh::renderer::add_team_colours(ui, colours);
        for (const Rgb added : ADDED_TEAM_RGB) {
            static_cast<void>(colours.find_or_add(half(added)));
        }
    }
};

// A sprite two pixels wide: the outline and `team`.
StaticSprite two_pixels(PaletteRegistry& bank, std::uint8_t outline, std::uint8_t team, std::int16_t width = 2) {
    // The record's own two colours are the bank's, so a pixel keeps its colour.
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width), team);
    pixels.front() = outline;
    auto sprite = wh::assets::read_sprite(
        sprite_record(static_cast<std::uint16_t>(width), 1,
                      {{.left = 0, .top = 0, .right = width, .bottom = 1, .pixels = pixels}}, 1, 0, 0x100),
        bank);
    REQUIRE(sprite.has_value());
    auto decoded = StaticSprite::decode(std::move(*sprite), FrameRounding::ROUND);
    REQUIRE(decoded.has_value());
    return std::move(*decoded);
}

// A font of one glyph, its first colour `colour`.
wh::assets::Font font_of(PaletteRegistry& bank, Rgb colour, std::uint16_t width = 2, std::size_t glyphs = 1) {
    std::vector<wh::renderer::testing::GlyphRecord> letters;
    for (std::size_t glyph = 0; glyph < glyphs; ++glyph) {
        letters.push_back({.character = static_cast<std::uint8_t>('A' + glyph), .width = width});
    }

    auto record = font_record(10, letters);
    // The record's colours follow its magic, its size and its two counts.
    constexpr std::size_t COLOURS_AT = 12;
    record.at(COLOURS_AT) = colour.red;
    record.at(COLOURS_AT + 1) = colour.green;
    record.at(COLOURS_AT + 2) = colour.blue;
    auto font = wh::assets::read_font(record, bank);
    REQUIRE(font.has_value());
    return std::move(*font);
}

}  // namespace

TEST_CASE("the added colours take entries of their own in the UI palette, or a full bank's nearest", "[team-colours]") {
    const Bank bank;
    for (std::size_t added = 0; added < ADDED_TEAM_RGB.size(); ++added) {
        CHECK(bank.colours.colour(static_cast<std::uint8_t>(bank.ui.at(WA_UI_PALETTE_SIZE + added))) ==
              ADDED_TEAM_RGB.at(added));
    }

    PaletteRegistry full(1, 1);
    const std::uint8_t only = full.find_or_add(OUTLINE).value();
    UiPalette ui{};
    wh::renderer::add_team_colours(ui, full);
    CHECK(ui.at(WA_UI_PALETTE_SIZE) == only);
}

TEST_CASE("a pixel of the six is made in an added colour by the same mixture", "[team-colours]") {
    const Bank bank;
    const std::array<std::uint8_t, 6> same{bank.outline, bank.outline, bank.outline,
                                           bank.outline, bank.outline, bank.outline};
    for (std::size_t added = 0; added < ADDED_TEAM_RGB.size(); ++added) {
        const std::size_t entry = WA_UI_PALETTE_SIZE + added;
        CHECK(team_pixel(same, bank.ui, entry, bank.colours) == bank.outline);
        CHECK(bank.colours.colour(team_pixel(bank.whole, bank.ui, entry, bank.colours)) == ADDED_TEAM_RGB.at(added));
        const Rgb halved = bank.colours.colour(team_pixel(bank.halves, bank.ui, entry, bank.colours));
        CHECK(halved == half(ADDED_TEAM_RGB.at(added)));
    }

    // Teams all of one colour say nothing of a pixel's share: the first's.
    UiPalette one = bank.ui;
    std::fill_n(one.begin() + 1, 6, bank.whole[0]);
    CHECK(team_pixel(bank.halves, one, WA_UI_PALETTE_SIZE, bank.colours) == bank.halves[0]);
}

TEST_CASE("each family of team sprites gets the added colours; one not whole or not alike is left out",
          "[team-colours]") {
    Bank bank;
    SpriteSet sprites;
    const auto add_family = [&](Sprite first, std::size_t count, std::int16_t last_width) {
        for (std::size_t team = 0; team < count; ++team) {
            const auto id = static_cast<std::uint32_t>(std::to_underlying(first) + team);
            REQUIRE(
                sprites.add_static(id, two_pixels(bank.colours, 1, 2, team + 1 == count ? last_width : std::int16_t{2}))
                    .has_value());
        }
    };
    add_family(Sprite::CRSHAIRR, 6, 2);
    add_family(Sprite::ARROWDNR, 5, 2);
    add_family(Sprite::ARROWSDR, 6, 3);
    REQUIRE(wh::renderer::add_team_sprites(sprites, bank.ui, bank.colours).has_value());
    for (std::int32_t colour = 6; colour < 10; ++colour) {
        CHECK(sprites.kind(wh::ids::team_sprite(Sprite::CRSHAIRR, colour)) == SpriteKind::STATIC);
        CHECK(sprites.kind(wh::ids::team_sprite(Sprite::ARROWDNR, colour)) != SpriteKind::STATIC);
        CHECK(sprites.kind(wh::ids::team_sprite(Sprite::ARROWSDR, colour)) != SpriteKind::STATIC);
    }

    // They are there already.
    const auto again = wh::renderer::add_team_sprites(sprites, bank.ui, bank.colours);
    REQUIRE_FALSE(again.has_value());
    CHECK(again.error().id == wh::ids::added_team_sprite(0, 0));
}

TEST_CASE("each style of team fonts gets the added colours; one not whole or not alike is left out", "[team-colours]") {
    Bank bank;
    FontTable fonts;
    for (std::size_t team = 0; team < TEAMS.size(); ++team) {
        const bool last = team + 1 == TEAMS.size();
        fonts.at(team) = font_of(bank.colours, TEAMS.at(team));
        // Of the next style's fonts one has a wider glyph.
        fonts.at(8 + team) = font_of(bank.colours, TEAMS.at(team), last ? 3 : 2);
    }

    wh::renderer::add_team_fonts(fonts, bank.ui, bank.colours);
    for (std::size_t added = 0; added < ADDED_TEAM_RGB.size(); ++added) {
        const auto& font = fonts.at(static_cast<std::size_t>(wh::renderer::added_team_font(0, added)) - 1);
        REQUIRE(font.has_value());
        const auto image = font->glyph_image(0);
        CHECK(bank.colours.colour(image.pixels[0]) == ADDED_TEAM_RGB.at(added));
        // The glyph's other colour is every team's.
        CHECK(image.pixels[1] == fonts.at(0)->glyph_image(0).pixels[1]);
        CHECK_FALSE(fonts.at(static_cast<std::size_t>(wh::renderer::added_team_font(1, added)) - 1).has_value());
        CHECK_FALSE(fonts.at(static_cast<std::size_t>(wh::renderer::added_team_font(2, added)) - 1).has_value());
    }

    // A glyph more in one of them, too.
    fonts.at(5) = font_of(bank.colours, TEAMS.at(5), 2, 2);
    wh::renderer::add_team_fonts(fonts, bank.ui, bank.colours);
    CHECK_FALSE(fonts.at(static_cast<std::size_t>(wh::renderer::added_team_font(0, 0)) - 1).has_value());
}
