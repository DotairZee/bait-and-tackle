// SPDX-License-Identifier: GPL-3.0-or-later
// What the weapon panel's two pictures draw alike, its weapons' and its
// crafting tab's: the box and its border, a cell's frame and icon, the pages'
// tabs along the top and the alliances' along the bottom, all in WA's panel's
// look.
#pragma once

#include <wh/renderer/match_view/hud/panel_pages.hh>
#include <wh/renderer/match_view/hud/weapon_panel_picture.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/renderer/raster/image_view.hh>
#include <wh/renderer/raster/indexed_surface.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace wh::renderer::match_view {

// The UI colours' entries.
enum class PanelColour : std::uint8_t {
    SUPER = 0,
    UTILITY = 1,
    GRID = 6,
    BACKDROP = 7,
    HOVERED = 8,
};
inline constexpr std::size_t FIXED_PANEL_COLOURS = 9;

inline constexpr std::int32_t PANEL_CELL = 29;  // a cell's pitch
inline constexpr std::int32_t PANEL_ICON = 24;
inline constexpr std::int32_t PANEL_NAME_FONT = 15;
inline constexpr std::int32_t PANEL_DIM_NAME_FONT = 16;
inline constexpr std::int32_t PANEL_RIGHT_ALIGNED = 0x20000;  // the font id's flag: drawn back from x

// A picture being drawn, in the look's colours, FIXED_PANEL_COLOURS of them at
// least.
struct PanelInk {
    renderer::IndexedSurface& picture;
    std::span<const std::int32_t> colours;

    [[nodiscard]] std::int32_t colour(PanelColour entry) const { return colours[static_cast<std::size_t>(entry)]; }
};

// The alliances' tabs below the panel's grid, `lines` lines between them.
struct AllianceTabs {
    std::int32_t width = 0;  // the panel's
    std::int32_t height = 0;
    std::int32_t pitch = 0;
    std::int32_t shown = 0;
    std::int32_t lines = 0;
    std::span<const std::int32_t> colours;  // each one's colour number
};

// The box, its corners cleared; and its double border, over what is in it.
void draw_panel_ground(const PanelInk& ink, std::int32_t width, std::int32_t height);
void draw_panel_border(const PanelInk& ink, std::int32_t width, std::int32_t height);

// The frame round the icon at a place, and the icon there.
void draw_cell_frame(const PanelInk& ink, std::int32_t left, std::int32_t top, std::int32_t frame);
[[nodiscard]] std::expected<void, WeaponPanelError> draw_cell_icon(const PanelInk& ink, std::int32_t left,
                                                                   std::int32_t top, const renderer::ImageView& icon);
// Every other pixel of a block, by the parity of its offsets.
void draw_hatch(const PanelInk& ink, std::int32_t left, std::int32_t top, std::int32_t first, std::int32_t last,
                std::int32_t colour);

[[nodiscard]] std::expected<void, WeaponPanelError> draw_alliance_boxes(const PanelInk& ink, const AllianceTabs& tabs);
void draw_alliance_lines(const PanelInk& ink, const AllianceTabs& tabs);
// A tab framed, under the cursor when it is an alliance's, else cleared; the
// tab's number is compared unsigned, as WA.exe does.
void draw_alliance_frame(const PanelInk& ink, const AllianceTabs& tabs, std::int32_t tab, bool hovered);

// The pages' tabs, the shown one open to what is below it, `hovered` the one
// under the cursor, past them for none.
[[nodiscard]] std::expected<void, WeaponPanelError> draw_page_tabs(const PanelInk& ink,
                                                                   std::span<const PanelPage> pages,
                                                                   std::int32_t hovered, TextDriver& text);

// How wide a line is; a character the font lacks is none.
[[nodiscard]] std::int32_t text_width(TextDriver& text, std::int32_t font, std::string_view line);

}  // namespace wh::renderer::match_view
