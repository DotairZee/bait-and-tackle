// SPDX-License-Identifier: GPL-3.0-or-later
#include <hud/panel_parts.hh>

#include <wh/renderer/raster/blit.hh>
#include <wh/renderer/raster/clipped.hh>

#include <algorithm>
#include <utility>

namespace wh::renderer::match_view {

namespace {

constexpr std::int32_t ICON_INSET = 4;  // the icon picture's part drawn, from (4, 4)
constexpr std::int32_t WA_TABS = 6;
constexpr std::int32_t TAB_LEFT = 5;  // an alliance's box in its tab
constexpr std::int32_t TAB_RIGHT = 2;         // from the next tab
constexpr std::int32_t TAB_TOP = 18;          // from the picture's bottom
constexpr std::int32_t TAB_BOTTOM = 5;
constexpr std::int32_t TAB_INSET = 3;         // the boxes of the alliances not shown
constexpr std::int32_t TAB_FRAME_TOP = 20;    // a hovered tab's frame, from the bottom
constexpr std::int32_t TAB_FRAME_BOTTOM = 4;
constexpr std::int32_t TAB_FRAME_LEFT = 3;    // its right side is the next tab
constexpr std::int32_t TAB_LINE = 1;          // the line between two tabs, from the second
constexpr std::int32_t TABS_HEIGHT = 21;      // the alliances' row below the grid
constexpr std::int32_t TAB_LINES = 23;        // its two top lines, from the bottom
// A page's tab: how far its frame is inside it, and the line under it.
constexpr std::int32_t PAGE_FRAME = 3;
constexpr std::int32_t PAGE_LINE = 1;
constexpr std::int32_t PAGE_TEXT_TOP = 8;

}  // namespace

void draw_panel_ground(const PanelInk& ink, std::int32_t width, std::int32_t height) {
    renderer::fill_rect_clipped(ink.picture, 0, 0, width, height, ink.colour(PanelColour::BACKDROP));
    ink.picture.put_pixel(0, 0, 0);
    ink.picture.put_pixel(width - 1, 0, 0);
    ink.picture.put_pixel(0, height - 1, 0);
    ink.picture.put_pixel(width - 1, height - 1, 0);
}

void draw_panel_border(const PanelInk& ink, std::int32_t width, std::int32_t height) {
    const std::int32_t grid = ink.colour(PanelColour::GRID);
    for (const std::int32_t y : {0, 1, height - 2, height - 1}) {
        renderer::fill_row_clipped(ink.picture, 1, width - 1, y, grid);
    }

    for (const std::int32_t x : {0, 1, width - 2, width - 1}) {
        renderer::fill_column_clipped(ink.picture, x, 1, height - 1, grid);
    }

    ink.picture.put_pixel(2, 2, grid);
    ink.picture.put_pixel(width - 3, 2, grid);
    ink.picture.put_pixel(2, height - 3, grid);
    ink.picture.put_pixel(width - 3, height - 3, grid);
}

void draw_cell_frame(const PanelInk& ink, std::int32_t left, std::int32_t top, std::int32_t frame) {
    renderer::fill_row_clipped(ink.picture, left - 1, left + PANEL_ICON + 1, top - 1, frame);
    renderer::fill_row_clipped(ink.picture, left - 1, left + PANEL_ICON + 1, top + PANEL_ICON, frame);
    renderer::fill_column_clipped(ink.picture, left - 1, top - 1, top + PANEL_ICON, frame);
    renderer::fill_column_clipped(ink.picture, left + PANEL_ICON, top - 1, top + PANEL_ICON, frame);
}

std::expected<void, WeaponPanelError> draw_cell_icon(const PanelInk& ink, std::int32_t left, std::int32_t top,
                                                     const renderer::ImageView& icon) {
    if (!renderer::blit_rect(ink.picture, {.x = left,
                                           .y = top,
                                           .width = PANEL_ICON,
                                           .height = PANEL_ICON,
                                           .source = icon,
                                           .source_x = ICON_INSET,
                                           .source_y = ICON_INSET})) {
        return std::unexpected(WeaponPanelError::ICON_OUTSIDE);
    }

    return {};
}

void draw_hatch(const PanelInk& ink, std::int32_t left, std::int32_t top, std::int32_t first, std::int32_t last,
                std::int32_t colour) {
    for (std::int32_t across = first; across < last; ++across) {
        for (std::int32_t down = first; down < last; ++down) {
            if (((across ^ down) & 1) != 0) {
                ink.picture.put_pixel(left + across, top + down, colour);
            }
        }
    }
}

std::expected<void, WeaponPanelError> draw_alliance_boxes(const PanelInk& ink, const AllianceTabs& tabs) {
    for (std::size_t tab = 0; tab < tabs.colours.size(); ++tab) {
        const auto at = static_cast<std::int32_t>(tab);
        const std::int32_t inset = tabs.shown != at ? TAB_INSET : 0;
        const std::int32_t number = tabs.colours[tab];
        if (number < 0 || static_cast<std::size_t>(number) >= ink.colours.size()) {
            return std::unexpected(WeaponPanelError::COLOUR_OUTSIDE);
        }

        renderer::fill_rect_clipped(ink.picture, (tabs.pitch * at) + TAB_LEFT + inset, tabs.height - TAB_TOP + inset,
                                    (tabs.pitch * (at + 1)) - TAB_RIGHT - inset, tabs.height - TAB_BOTTOM - inset,
                                    ink.colours[static_cast<std::size_t>(number)]);
    }

    return {};
}

void draw_alliance_lines(const PanelInk& ink, const AllianceTabs& tabs) {
    const std::int32_t grid = ink.colour(PanelColour::GRID);
    for (std::int32_t line = 1; line <= tabs.lines; ++line) {
        renderer::fill_column_clipped(ink.picture, (tabs.pitch * line) + TAB_LINE, tabs.height - TABS_HEIGHT,
                                      tabs.height - 1, grid);
    }

    renderer::fill_row_clipped(ink.picture, 1, tabs.width - 1, tabs.height - TAB_LINES, grid);
    renderer::fill_row_clipped(ink.picture, 1, tabs.width - 1, tabs.height - TAB_LINES + 1, grid);
}

void draw_alliance_frame(const PanelInk& ink, const AllianceTabs& tabs, std::int32_t tab, bool hovered) {
    const auto active = static_cast<std::int32_t>(tabs.colours.size());
    if (static_cast<std::uint32_t>(tab) >= static_cast<std::uint32_t>(std::max(active, WA_TABS))) {
        return;
    }

    const std::int32_t frame = ink.colour(hovered && tab < active ? PanelColour::HOVERED : PanelColour::BACKDROP);
    const std::int32_t left = (tabs.pitch * tab) + TAB_FRAME_LEFT;
    const std::int32_t next = tabs.pitch * (tab + 1);
    const std::int32_t top = tabs.height - TAB_FRAME_TOP;
    const std::int32_t bottom = tabs.height - TAB_FRAME_BOTTOM;
    renderer::fill_row_clipped(ink.picture, left, next, top, frame);
    renderer::fill_row_clipped(ink.picture, left, next, bottom, frame);
    renderer::fill_column_clipped(ink.picture, left, top, bottom, frame);
    renderer::fill_column_clipped(ink.picture, next - 1, top, bottom, frame);
}

std::expected<void, WeaponPanelError> draw_page_tabs(const PanelInk& ink, std::span<const PanelPage> pages,
                                                     std::int32_t hovered, TextDriver& text) {
    for (std::size_t index = 0; index < pages.size(); ++index) {
        const PanelPage& page = pages[index];
        const std::int32_t right = page.tab.left + page.tab.width;
        const std::int32_t bottom = page.tab.top + page.tab.height + PAGE_LINE;
        renderer::fill_column_clipped(ink.picture, right, page.tab.top + 1, bottom, ink.colour(PanelColour::GRID));
        renderer::fill_row_clipped(ink.picture, page.tab.left + 2, right, bottom,
                                   ink.colour(page.shown ? PanelColour::BACKDROP : PanelColour::GRID));

        const std::int32_t frame =
            ink.colour(std::cmp_equal(index, hovered) ? PanelColour::HOVERED : PanelColour::BACKDROP);
        const std::int32_t left = page.tab.left + PAGE_FRAME;
        const std::int32_t top = page.tab.top + PAGE_FRAME;
        renderer::fill_row_clipped(ink.picture, left, right - PAGE_LINE, top, frame);
        renderer::fill_row_clipped(ink.picture, left, right - PAGE_LINE, bottom - PAGE_FRAME, frame);
        renderer::fill_column_clipped(ink.picture, left, top, bottom - PAGE_FRAME, frame);
        renderer::fill_column_clipped(ink.picture, right - PAGE_LINE - 1, top, bottom - PAGE_FRAME, frame);

        const std::int32_t font = page.shown ? PANEL_NAME_FONT : PANEL_DIM_NAME_FONT;
        const std::int32_t middle = (page.tab.width - text_width(text, font, page.name)) / 2;
        if (!text.draw_string(font, ink.picture, page.tab.left + middle, page.tab.top + PAGE_TEXT_TOP, page.name)) {
            return std::unexpected(WeaponPanelError::TEXT_NO_FONT);
        }
    }

    return {};
}

std::int32_t text_width(TextDriver& text, std::int32_t font, std::string_view line) {
    std::int32_t width = 0;
    for (const char character : line) {
        width += text.char_advance(font, static_cast<std::uint8_t>(character)).value_or(0);
    }

    return width;
}

}  // namespace wh::renderer::match_view
