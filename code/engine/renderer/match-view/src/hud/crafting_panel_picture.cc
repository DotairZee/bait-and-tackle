// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/match_view/hud/crafting_panel_picture.hh>

#include <hud/panel_parts.hh>

#include <wh/renderer/raster/blit.hh>
#include <wh/renderer/raster/clipped.hh>
#include <wh/sim/state/crafting.hh>

#include <algorithm>
#include <format>
#include <optional>
#include <string_view>
#include <utility>

namespace wh::renderer::match_view {

namespace {

// The small fonts: white for what can be read as it is, grey for a remark, and
// red for too few of a part.
constexpr std::int32_t SMALL_FONT = 7;
constexpr std::int32_t REMARK_FONT = 8;
constexpr std::int32_t TOO_FEW_FONT = 1;
constexpr std::int32_t SMALL_LINE = 12;

// The blit's mode that leaves out index 0.
constexpr std::int32_t SEE_THROUGH = 1;

// A part's picture in its box or beside its count.
constexpr std::int32_t PART_TOP = 3;
constexpr std::int32_t COUNT_LEFT = 25;
constexpr std::int32_t COUNT_TOP = 11;
constexpr std::int32_t PART_PITCH = 36;
// A button's label and its first part.
constexpr std::int32_t LABEL_LEFT = 6;
constexpr std::int32_t LABEL_TOP = 7;
constexpr std::int32_t LABEL_GAP = 8;
constexpr std::int32_t COLUMN_LINE = 3;  // the grid's lines, left of the icons

class CraftingPainter {
public:
    CraftingPainter(const CraftingPanelScene& scene, const WeaponPanelLook& look, CraftingPartPictures parts,
                    renderer::IndexedSurface& picture, TextDriver& text)
        : scene_(scene)
        , look_(look)
        , parts_(parts)
        , ink_{.picture = picture, .colours = look.colours}
        , text_(text) {}

    std::expected<void, WeaponPanelError> draw() {
        if (look_.colours.size() < FIXED_PANEL_COLOURS) {
            return std::unexpected(WeaponPanelError::COLOUR_OUTSIDE);
        }

        const AllianceTabs alliances{.width = scene_.width,
                                     .height = scene_.height,
                                     .pitch = scene_.tab_pitch,
                                     .shown = scene_.shown_alliance,
                                     .lines = static_cast<std::int32_t>(scene_.alliance_colours.size()),
                                     .colours = scene_.alliance_colours};
        draw_panel_ground(ink_, scene_.width, scene_.height);
        draw_grid_lines();
        draw_panel_border(ink_, scene_.width, scene_.height);
        keep(draw_page_tabs(ink_, scene_.pages, scene_.hovered_page, text_));
        draw_parts();
        draw_cells(scene_.weapons);
        draw_cells(scene_.family);
        draw_line(scene_.named, PANEL_NAME_FONT);
        draw_line(scene_.chosen, PANEL_NAME_FONT);
        draw_about();
        draw_buttons();
        draw_line(scene_.status, SMALL_FONT);
        if (scene_.multiple_alliances) {
            keep(draw_alliance_boxes(ink_, alliances));
            draw_alliance_lines(ink_, alliances);
            if (scene_.hovered_alliance >= 0) {
                draw_alliance_frame(ink_, alliances, scene_.hovered_alliance, true);
            }
        }

        return refused_;
    }

private:
    // The first refusal; the rest is drawn all the same.
    void keep(const std::expected<void, WeaponPanelError>& drawn) {
        if (refused_ && !drawn) {
            refused_ = drawn;
        }
    }

    void write(std::int32_t font, std::int32_t x, std::int32_t y, std::string_view line) {
        if (!line.empty() && !text_.draw_string(font, ink_.picture, x, y, line)) {
            keep(std::unexpected(WeaponPanelError::TEXT_NO_FONT));
        }
    }

    void draw_line(const CraftingLine& line, std::int32_t font) {
        write(font, line.box.left, line.box.top, line.text);
        write(font | PANEL_RIGHT_ALIGNED, line.box.left + line.box.width, line.box.top, line.end);
    }

    void draw_grid_lines() {
        const std::int32_t grid = ink_.colour(PanelColour::GRID);
        const std::int32_t bottom = scene_.grid_top + (PANEL_CELL * scene_.rows) + 1;
        for (std::int32_t row = 0; row <= scene_.rows; ++row) {
            renderer::fill_row_clipped(ink_.picture, 1, scene_.width - 1, scene_.grid_top + (PANEL_CELL * row) + 1,
                                       grid);
        }

        for (std::int32_t column = 1; column < scene_.columns && !scene_.weapons.empty(); ++column) {
            renderer::fill_column_clipped(ink_.picture,
                                          scene_.weapons.front().box.left + (PANEL_CELL * column) - COLUMN_LINE,
                                          scene_.grid_top + 1, bottom, grid);
        }

        // The line between the one under the cursor and the one chosen.
        renderer::fill_row_clipped(ink_.picture, 1, scene_.width - 1,
                                   scene_.named.box.top + scene_.named.box.height + 1, grid);
    }

    // Nothing for one with no picture.
    void draw_part(std::size_t part, std::int32_t x, std::int32_t y) {
        const std::optional<renderer::ImageView> picture = part < parts_.size() ? parts_[part] : std::nullopt;
        if (!picture) {
            return;
        }

        if (!renderer::blit_rect(ink_.picture, {.x = x,
                                                .y = y,
                                                .width = std::min(PANEL_ICON, picture->width),
                                                .height = std::min(PANEL_ICON, picture->height),
                                                .source = *picture,
                                                .transform = SEE_THROUGH})) {
            keep(std::unexpected(WeaponPanelError::ICON_OUTSIDE));
        }
    }

    void draw_count(std::int32_t x, std::int32_t y, const CraftingCount& count) {
        draw_part(count.part, x, y);

        write(count.too_few ? TOO_FEW_FONT : SMALL_FONT, x + COUNT_LEFT, y + COUNT_TOP, std::to_string(count.count));
    }

    void draw_box(const PanelBoxAt& box, PanelColour frame) {
        const std::int32_t colour = ink_.colour(frame);
        const std::int32_t right = box.left + box.width;
        const std::int32_t bottom = box.top + box.height;
        renderer::fill_row_clipped(ink_.picture, box.left, right, box.top, colour);
        renderer::fill_row_clipped(ink_.picture, box.left, right, bottom - 1, colour);
        renderer::fill_column_clipped(ink_.picture, box.left, box.top, bottom, colour);
        renderer::fill_column_clipped(ink_.picture, right - 1, box.top, bottom, colour);
    }

    void draw_parts() {
        for (const CraftingPartHeld& part : scene_.parts) {
            draw_count(part.box.left, part.box.top + PART_TOP, part.held);
        }
    }

    void draw_cells(std::span<const CraftingCell> cells) {
        for (const CraftingCell& cell : cells) {
            if (cell.chosen || cell.hovered) {
                draw_cell_frame(ink_, cell.box.left, cell.box.top,
                                ink_.colour(cell.hovered ? PanelColour::HOVERED : PanelColour::UTILITY));
            }

            const std::size_t kind = ids::weapon_index(cell.kind);
            if (kind >= look_.icons.size()) {
                keep(std::unexpected(WeaponPanelError::KIND_OUTSIDE));
                continue;
            }

            const WeaponIcons& icons = look_.icons[kind];
            const bool lit = cell.hovered && !cell.off;
            if (const auto& icon = lit && icons.hovered ? icons.hovered : icons.plain; icon) {
                keep(draw_cell_icon(ink_, cell.box.left, cell.box.top, *icon));
            }

            if (cell.off || cell.making) {
                draw_hatch(ink_, cell.box.left, cell.box.top, 0, PANEL_ICON, ink_.colour(PanelColour::BACKDROP));
            }

            // The gear over what is on the bench.
            if (cell.making) {
                draw_part(std::to_underlying(sim::CraftingPart::COG), cell.box.left, cell.box.top);
            }
        }
    }

    // Broken at the last space that fits.
    void draw_about() {
        const PanelBoxAt& box = scene_.chosen.box;
        std::int32_t top = box.top + scene_.line_height;
        std::string_view rest = scene_.about;
        while (!rest.empty()) {
            std::size_t taken = rest.size();
            while (text_width(text_, REMARK_FONT, rest.substr(0, taken)) > box.width) {
                const std::size_t space = rest.substr(0, taken).rfind(' ');
                if (space == std::string_view::npos || space == 0) {
                    break;
                }

                taken = space;
            }

            write(REMARK_FONT, box.left, top, rest.substr(0, taken));
            top += SMALL_LINE;
            rest.remove_prefix(std::min(taken + 1, rest.size()));
        }
    }

    void draw_buttons() {
        for (const CraftingButton& button : scene_.buttons) {
            const PanelColour frame = button.hovered ? PanelColour::HOVERED : PanelColour::GRID;
            draw_box(button.box, frame);
            const std::int32_t font = button.off ? PANEL_DIM_NAME_FONT : PANEL_NAME_FONT;
            write(font, button.box.left + LABEL_LEFT, button.box.top + LABEL_TOP, button.label);
            std::int32_t x = button.box.left + LABEL_LEFT + text_width(text_, font, button.label) + LABEL_GAP;
            for (const CraftingCount& count : button.parts) {
                draw_count(x, button.box.top + 2, count);
                x += PART_PITCH;
            }

            write(REMARK_FONT, button.note_box.left, button.note_box.top, button.note);
        }
    }

    const CraftingPanelScene& scene_;
    const WeaponPanelLook& look_;
    CraftingPartPictures parts_;
    PanelInk ink_;
    TextDriver& text_;
    std::expected<void, WeaponPanelError> refused_{};
};

}  // namespace

std::expected<void, WeaponPanelError> draw_crafting_panel(const CraftingPanelScene& scene, const WeaponPanelLook& look,
                                                          CraftingPartPictures parts, renderer::IndexedSurface& picture,
                                                          TextDriver& text) {
    return CraftingPainter(scene, look, parts, picture, text).draw();
}

}  // namespace wh::renderer::match_view
