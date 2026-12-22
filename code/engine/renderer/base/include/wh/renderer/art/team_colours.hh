// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer's four team colours past WA.exe's six, which a Bait & Tackle
// match can have, and the pictures the game has one of for each team colour, in
// them: the aim's crosshairs, the arrows over the worm on its turn, the cursors, the
// marks and the fonts.
//
// The game draws each of those pictures six times, alike but for the colour,
// out of one shared palette. So a pixel is a colour of its own (an outline, a
// highlight) with a share of the team's in it, and the six say how much of
// each. The added pictures are made from the player's own files by the same
// mixture, in the nearest colours the sprites' bank has.
//
// The bank has room for the four once the game's art is loaded, so nothing of
// the game's changes its index. A match without an added colour has none of
// this.
#pragma once

#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/ids/teams.hh>
#include <wh/renderer/art/match_fonts.hh>
#include <wh/renderer/art/match_sprites.hh>
#include <wh/renderer/art/ui_palette.hh>
#include <wh/renderer/driver/sprite_set.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace wh::renderer {

// Orange, teal, brown and violet. Each is told from the other nine, from the
// grey and white of the panels and from the game's alternate team colours, with
// each of the three kinds of colour blindness at least as well as the game's
// six are from each other, and is as readable as text on the names' black
// (a contrast of 4.5 to 1 or more).
inline constexpr std::array<assets::Rgb, ids::ADDED_TEAM_COLOURS> ADDED_TEAM_RGB{{
    {.red = 232, .green = 112, .blue = 0},
    {.red = 24, .green = 136, .blue = 124},
    {.red = 168, .green = 102, .blue = 70},
    {.red = 140, .green = 100, .blue = 180},
}};

// Gives the added colours their entries of the UI palette: indices of the
// sprites' bank, or its nearest when it is full.
void add_team_colours(UiPalette& ui, assets::PaletteRegistry& bank);

// Where the six pictures of a family differ, the seventh: the index in `bank`
// for a pixel that is `six` in WA.exe's team colours, for the team colour at
// `entry` of the palette. A pixel the six agree on stays.
[[nodiscard]] std::uint8_t team_pixel(std::span<const std::uint8_t, ids::WA_TEAM_COLOURS> six, const UiPalette& ui,
                                      std::size_t entry, const assets::PaletteRegistry& bank);

// Registers the added colours' sprites (ids::added_team_sprite) in `sprites`.
// A family with one of its six missing, or not like the others, is left out.
[[nodiscard]] std::expected<void, SpriteLoadFailure> add_team_sprites(SpriteSet& sprites, const UiPalette& ui,
                                                                      assets::PaletteRegistry& bank);

// Adds the added colours' fonts (added_team_font), in the same way.
void add_team_fonts(FontTable& fonts, const UiPalette& ui, const assets::PaletteRegistry& bank);

}  // namespace wh::renderer
