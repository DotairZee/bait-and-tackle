// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer's HUD fonts, registered as the game registers them:
// - fonts 1..28 from the Gfx archive into the sprites' bank;
// - fonts 1..23 extended with Data\Gfx\FontExt\{sml,std,med}2.fex, ramped
//   to their UI palette colour;
// - the clock font, 28, given its two built glyphs over UI entry 8.
#pragma once

#include <wh/assets/dir_archive.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/text/font.hh>
#include <wh/ids/teams.hh>
#include <wh/renderer/art/ui_palette.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <variant>

namespace wh::renderer {

// The display driver's font table: font id at index id - 1.
inline constexpr std::size_t WA_FONT_COUNT = 31;
// The text styles with a font for each team colour, small, standard and
// medium, and after WA.exe's fonts those of the added team colours
// (team_colours.hh), a style's together.
inline constexpr std::size_t TEAM_FONT_STYLES = 3;
inline constexpr std::size_t MATCH_FONT_COUNT = WA_FONT_COUNT + (TEAM_FONT_STYLES * ids::ADDED_TEAM_COLOURS);

// The font of the added colour `added`, from 0, in a style.
[[nodiscard]] constexpr std::int32_t added_team_font(std::size_t style, std::size_t added) {
    return static_cast<std::int32_t>(WA_FONT_COUNT + (style * ids::ADDED_TEAM_COLOURS) + added + 1);
}

using FontTable = std::array<std::optional<assets::Font>, MATCH_FONT_COUNT>;

// A file the match reads from the game's folder rather than an archive.
struct NamedFile {
    std::string_view path{};
    std::span<const std::uint8_t> bytes{};
};

struct FontLoadFailure {
    std::uint8_t id = 0;
    std::variant<assets::RecordError, assets::FontError> error{};
};

// The HUD fonts into `fonts`, the colours into `bank`. A font the archive
// lacks, or an extension file `extensions` lacks, is left out as WA.exe leaves
// it.
[[nodiscard]] std::expected<void, FontLoadFailure> register_hud_fonts(FontTable& fonts, const assets::DirArchive& gfx,
                                                                      assets::PaletteRegistry& bank,
                                                                      const UiPalette& ui,
                                                                      std::span<const NamedFile> extensions);

}  // namespace wh::renderer
