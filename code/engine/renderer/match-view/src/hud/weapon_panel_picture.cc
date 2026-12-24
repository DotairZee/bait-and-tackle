// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/match_view/hud/weapon_panel_picture.hh>

#include <hud/panel_parts.hh>

#include <wh/renderer/raster/clipped.hh>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

namespace wh::renderer::match_view {

namespace {

constexpr std::int32_t LABEL_X = 6;
constexpr std::int32_t GRID_X = 33;
constexpr std::int32_t ROW_TOP = 4;          // a row's cells and label below its line
constexpr std::int32_t HATCH_FIRST = -1;     // a cell's hatch, around its icon
constexpr std::int32_t HATCH_LAST = 25;
constexpr std::int32_t LABEL_HATCH_LEFT = 3;  // the label's hatch, left of the grid
constexpr std::int32_t LABEL_HATCH_RIGHT = 29;
constexpr std::int32_t ALLIANCE_ROW = 16;
constexpr std::int32_t PAGE_ROW = 17;
constexpr std::int32_t CELL = PANEL_CELL;
constexpr std::int32_t ICON_SIZE = PANEL_ICON;
constexpr std::int32_t NAME_FONT = PANEL_NAME_FONT;
constexpr std::int32_t RIGHT_ALIGNED = PANEL_RIGHT_ALIGNED;
constexpr std::int32_t TABS_HEIGHT = 21;      // the alliances' row below the grid
constexpr std::int32_t NAME_LINE_INSET = 3;
constexpr std::int32_t COUNT_INSET = 5;
constexpr std::int32_t LABEL_FONT = 8;
constexpr std::int32_t HOVERED_LABEL_FONT = 7;
constexpr std::int32_t DELAYED_NAME_FONT = 9;

// Its fixed set, and Select Worm as the scheme says.
constexpr std::array SUPER_WEAPONS{ids::Weapon::EARTH_QUAKE, ids::Weapon::SUICIDE_BOMBER, ids::Weapon::POSTAL_STRIKE,
                                   ids::Weapon::MINE_STRIKE, ids::Weapon::MOLE_SQUADRON,  ids::Weapon::BRIDGEKIT,
                                   ids::Weapon::SCALES,      ids::Weapon::SUPER_BANANA,   ids::Weapon::SALLY_ARMY,
                                   ids::Weapon::MB_BOMB,     ids::Weapon::MING_VASE,      ids::Weapon::SHEEP_STRIKE,
                                   ids::Weapon::CARPET_BOMB, ids::Weapon::DONKEY,         ids::Weapon::NUCLEAR_BOMB,
                                   ids::Weapon::ARMAGEDDON,  ids::Weapon::FREEZE,         ids::Weapon::MAGIC_BULLET};

bool super_frame(ids::Weapon weapon, bool select_worm_super) {
    return weapon == ids::Weapon::SELECT_WORM ? select_worm_super : std::ranges::contains(SUPER_WEAPONS, weapon);
}

// A weapon's place in the icon and unusable tables, once kind_at has
// checked it is in both.
std::size_t index_of(ids::Weapon weapon) { return static_cast<std::size_t>(std::to_underlying(weapon)); }

// The Jet Pack through the Crate Shower.
bool super_utility(ids::Weapon weapon) {
    return weapon >= ids::Weapon::JET_PACK && weapon <= ids::Weapon::CRATE_SHOWER;
}

class Painter {
public:
    Painter(const WeaponPanelPictureScene& scene, const WeaponPanelLook& look, renderer::IndexedSurface& picture,
            TextDriver& text)
        : scene_(scene)
        , look_(look)
        , ink_{.picture = picture, .colours = look.colours}
        , picture_(picture)
        , text_(text) {}

    std::expected<void, WeaponPanelError> draw() {
        if (const auto drawn = draw_grid(); !drawn) {
            return drawn;
        }

        // After the rebuild: the cell under the cursor framed and its weapon
        // named.
        if (scene_.hovered_column < 0 || scene_.hovered_row < 0) {
            return {};
        }

        if (const auto drawn = draw_cell(scene_.hovered_column, scene_.hovered_row, true); !drawn) {
            return drawn;
        }

        return draw_name_line(scene_.hovered_column, scene_.hovered_row);
    }

    std::expected<void, WeaponPanelError> draw_grid() {
        if (look_.colours.size() < FIXED_PANEL_COLOURS) {
            return std::unexpected(WeaponPanelError::COLOUR_OUTSIDE);
        }

        const std::int32_t grid = colour(PanelColour::GRID);
        const std::int32_t width = scene_.width;
        const std::int32_t height = scene_.height;
        const std::int32_t grid_top = scene_.grid_top;
        draw_panel_ground(ink_, width, height);

        if (scene_.multiple_alliances) {
            if (const auto drawn = draw_alliance_boxes(ink_, alliances()); !drawn) {
                return drawn;
            }
        }

        IndexShade carried = IndexShade::LIT;

        for (std::int32_t row = 0; row < scene_.row_count; ++row) {
            for (std::int32_t column = 0; column < scene_.column_count; ++column) {
                if (const auto drawn = draw_cell(column, row, false); !drawn) {
                    return drawn;
                }
            }

            const std::int32_t top = (CELL * row) + grid_top + ROW_TOP;
            if (const auto drawn = draw_label(row, top, LABEL_FONT, carried); !drawn) {
                return drawn;
            }
        }

        for (std::int32_t line = 0; line <= scene_.row_count; ++line) {
            renderer::fill_row_clipped(picture_, 1, width - 1, (CELL * line) + grid_top + 1, grid);
        }

        for (std::int32_t column = 0; column < scene_.column_count; ++column) {
            renderer::fill_column_clipped(picture_, (CELL * column) + GRID_X - 3, grid_top + 1,
                                          (CELL * scene_.row_count) + grid_top + 2, grid);
        }

        if (scene_.own_column != 0) {
            const std::int32_t line = (CELL * scene_.own_column) + GRID_X - 3;
            for (const std::int32_t x : {line - 1, line + 1}) {
                renderer::fill_column_clipped(picture_, x, grid_top + 1, (CELL * scene_.row_count) + grid_top + 2,
                                              grid);
            }
        }

        draw_panel_border(ink_, width, height);

        if (const auto drawn = draw_page_tabs(ink_, scene_.pages, -1, text_); !drawn) {
            return drawn;
        }

        if (scene_.multiple_alliances) {
            draw_alliance_lines(ink_, alliances());
        }

        return {};
    }

    std::expected<void, WeaponPanelError> draw_cell_alone(PanelCellAt at, bool hovered) {
        if (look_.colours.size() < FIXED_PANEL_COLOURS) {
            return std::unexpected(WeaponPanelError::COLOUR_OUTSIDE);
        }

        return draw_cell(at.column, at.row, hovered);
    }

    std::expected<void, WeaponPanelError> draw_name_line_alone(PanelCellAt at) {
        if (look_.colours.size() < FIXED_PANEL_COLOURS) {
            return std::unexpected(WeaponPanelError::COLOUR_OUTSIDE);
        }

        return draw_name_line(at.column, at.row);
    }

private:
    // Within the table, which draw() checked.
    [[nodiscard]] std::int32_t colour(PanelColour entry) const { return ink_.colour(entry); }

    // As many lines between the tabs as WA's grid has columns, or one between
    // each two where they stand closer.
    [[nodiscard]] AllianceTabs alliances() const {
        const auto tabs = static_cast<std::int32_t>(scene_.alliance_colours.size());
        return {.width = scene_.width,
                .height = scene_.height,
                .pitch = scene_.tab_pitch,
                .shown = scene_.shown_alliance,
                .lines = scene_.tab_pitch == CELL ? scene_.column_count : tabs - 1,
                .colours = scene_.alliance_colours};
    }

    // The label's strip, left of the grid: x from 3 to 28 against the row's
    // offsets from -1.
    void hatch_label_strip(std::int32_t top) {
        for (std::int32_t x = LABEL_HATCH_LEFT; x < LABEL_HATCH_RIGHT; ++x) {
            for (std::int32_t down = HATCH_FIRST; down < HATCH_LAST; ++down) {
                if (((x ^ down) & 1) != 0) {
                    picture_.put_pixel(x, top + down, look_.hatch);
                }
            }
        }
    }

    // A row's function-key label, greyed out where its pixels are black.
    std::expected<void, WeaponPanelError> draw_label(std::int32_t row, std::int32_t top, std::int32_t font,
                                                     IndexShade& carried) {
        if (!scene_.own_alliance) {
            hatch_label_strip(top);
        }

        if (static_cast<std::size_t>(row) >= scene_.row_groups.size()) {
            return std::unexpected(WeaponPanelError::GROUP_OUTSIDE);
        }

        const std::int32_t group = scene_.row_groups[static_cast<std::size_t>(row)];
        if (group < 0 || static_cast<std::size_t>(group) >= look_.group_labels.size()) {
            return std::unexpected(WeaponPanelError::GROUP_OUTSIDE);
        }

        const auto drawn =
            text_.draw_string(font, picture_, LABEL_X, top, look_.group_labels[static_cast<std::size_t>(group)]);
        if (!drawn) {
            return std::unexpected(WeaponPanelError::TEXT_NO_FONT);
        }

        if (scene_.own_alliance) {
            return {};
        }

        for (std::int32_t x = LABEL_X; x < LABEL_X + drawn->width; ++x) {
            for (std::int32_t down = 0; down < drawn->height; ++down) {
                if (((x ^ down) & 1) == 0) {
                    continue;
                }

                const IndexShade shade = look_.shades[picture_.at(x, top + down)];
                if (shade != IndexShade::NOT_HELD) {
                    carried = shade;
                }

                if (carried == IndexShade::BLACK) {
                    picture_.put_pixel(x, top + down, look_.hatch);
                }
            }
        }

        return {};
    }

    // A cell the counts and the cells both have (the cell's and the name line's
    // own bounds).
    [[nodiscard]] bool in_grid(std::int32_t column, std::int32_t row) const {
        return column >= 0 && row >= 0 && column < scene_.column_count && row < scene_.row_count &&
               static_cast<std::size_t>(row) < scene_.cells.size() &&
               static_cast<std::size_t>(column) < scene_.cells.front().size();
    }

    // The label of a cell's row, lit with it; a cell beside WA's rows has none.
    std::expected<void, WeaponPanelError> draw_cell_label(std::int32_t column, std::int32_t row, std::int32_t top,
                                                          bool hovered) {
        if (scene_.own_column != 0 && column >= scene_.own_column) {
            return {};
        }

        IndexShade carried = IndexShade::LIT;
        return draw_label(row, top, hovered ? HOVERED_LABEL_FONT : LABEL_FONT, carried);
    }

    [[nodiscard]] std::expected<ids::Weapon, WeaponPanelError> kind_at(std::int32_t column, std::int32_t row) const {
        const ids::Weapon kind = scene_.cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
        const auto number = std::to_underlying(kind);
        if (number < 0 || static_cast<std::size_t>(number) >= look_.icons.size() ||
            static_cast<std::size_t>(number) >= scene_.unusable.size()) {
            return std::unexpected(WeaponPanelError::KIND_OUTSIDE);
        }

        return kind;
    }

    [[nodiscard]] std::int32_t frame_colour(ids::Weapon kind, bool hovered) const {
        if (!hovered) {
            return colour(PanelColour::BACKDROP);
        }

        if (kind == ids::Weapon::NONE || scene_.unusable[index_of(kind)]) {
            return colour(PanelColour::GRID);
        }

        if (super_frame(kind, look_.select_worm_super)) {
            return colour(PanelColour::SUPER);
        }

        if (super_utility(kind)) {
            return colour(PanelColour::UTILITY);
        }

        return colour(PanelColour::HOVERED);
    }

    // A cell's frame, then its hatch, or its row's label and its icon.
    std::expected<void, WeaponPanelError> draw_cell(std::int32_t column, std::int32_t row, bool hovered) {
        if (scene_.multiple_alliances && row == ALLIANCE_ROW) {
            draw_alliance_frame(ink_, alliances(), column, hovered);
            return {};
        }

        if (row == PAGE_ROW) {
            return draw_page_tabs(ink_, scene_.pages, hovered ? column : -1, text_);
        }

        if (!in_grid(column, row)) {
            return {};
        }

        const auto kind = kind_at(column, row);
        if (!kind) {
            return std::unexpected(kind.error());
        }

        const std::int32_t left = GRID_X + (CELL * column);
        const std::int32_t top = (CELL * row) + scene_.grid_top + ROW_TOP;
        draw_cell_frame(ink_, left, top, frame_colour(*kind, hovered));

        if (*kind == ids::Weapon::NONE) {
            if (!scene_.own_alliance) {
                draw_hatch(ink_, left, top, HATCH_FIRST, HATCH_LAST, look_.hatch);
            }

            return {};
        }

        if (const auto drawn = draw_cell_label(column, row, top, hovered); !drawn) {
            return drawn;
        }

        const WeaponIcons& icons = look_.icons[index_of(*kind)];
        if (!(hovered ? icons.hovered : icons.plain)) {
            return {};
        }

        const bool unusable = scene_.unusable[index_of(*kind)];
        const std::optional<renderer::ImageView>& icon = hovered && !unusable ? icons.hovered : icons.plain;
        if (!icon) {
            return std::unexpected(WeaponPanelError::NO_PLAIN_ICON);
        }

        if (const auto drawn = draw_cell_icon(ink_, left, top, *icon); !drawn) {
            return drawn;
        }

        if (!scene_.own_alliance) {
            draw_hatch(ink_, left, top, HATCH_FIRST, HATCH_LAST, look_.hatch);
        } else if (unusable) {
            draw_hatch(ink_, left, top, 0, ICON_SIZE, colour(PanelColour::BACKDROP));
        }

        return {};
    }

    void hatch_name_line(std::int32_t top) {
        for (std::int32_t x = NAME_LINE_INSET; x < scene_.width - NAME_LINE_INSET; ++x) {
            for (std::int32_t down = 0; down < scene_.line_height; ++down) {
                if (((x ^ down) & 1) != 0) {
                    picture_.put_pixel(x, top + down, look_.hatch);
                }
            }
        }
    }

    // The line below the grid, cleared, and the hovered weapon's name (with its
    // delay, in another font) and its count on the right.
    std::expected<void, WeaponPanelError> draw_name_line(std::int32_t column, std::int32_t row) {
        const std::int32_t top =
            scene_.height - scene_.line_height - NAME_LINE_INSET - (scene_.multiple_alliances ? TABS_HEIGHT : 0);
        renderer::fill_rect_clipped(picture_, NAME_LINE_INSET, top, scene_.width - NAME_LINE_INSET,
                                    top + scene_.line_height, colour(PanelColour::BACKDROP));

        if (!scene_.name_line_open) {
            hatch_name_line(top);
        }

        if ((scene_.multiple_alliances && row == ALLIANCE_ROW) || !in_grid(column, row)) {
            return {};
        }

        if (scene_.cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] == ids::Weapon::NONE) {
            return {};
        }

        std::int32_t font = NAME_FONT;
        std::string name(scene_.hovered_name);

        if (scene_.hovered_delay != 0) {
            font = DELAYED_NAME_FONT;

            if (scene_.hovered_delay > 0) {
                name = std::format("{}({})", scene_.hovered_name, scene_.hovered_delay);
            }
        }

        if (!text_.draw_string(font, picture_, LABEL_X, top, name)) {
            return std::unexpected(WeaponPanelError::TEXT_NO_FONT);
        }

        if (scene_.hovered_count > 0 && !text_.draw_string(font | RIGHT_ALIGNED, picture_, scene_.width - COUNT_INSET,
                                                           top, std::format("x{}", scene_.hovered_count))) {
            return std::unexpected(WeaponPanelError::TEXT_NO_FONT);
        }

        if (!scene_.own_alliance) {
            hatch_name_line(top);
        }

        return {};
    }

    const WeaponPanelPictureScene& scene_;
    const WeaponPanelLook& look_;
    PanelInk ink_;
    renderer::IndexedSurface& picture_;
    TextDriver& text_;
};

}  // namespace

std::expected<void, WeaponPanelError> draw_weapon_panel_picture(const WeaponPanelPictureScene& scene,
                                                                const WeaponPanelLook& look,
                                                                renderer::IndexedSurface& picture, TextDriver& text) {
    return Painter(scene, look, picture, text).draw();
}

std::expected<void, WeaponPanelError> draw_weapon_panel_grid(const WeaponPanelPictureScene& scene,
                                                             const WeaponPanelLook& look,
                                                             renderer::IndexedSurface& picture, TextDriver& text) {
    return Painter(scene, look, picture, text).draw_grid();
}

std::expected<void, WeaponPanelError> draw_weapon_panel_cell(const WeaponPanelPictureScene& scene,
                                                             const WeaponPanelLook& look,
                                                             renderer::IndexedSurface& picture, TextDriver& text,
                                                             PanelCellAt at, bool hovered) {
    return Painter(scene, look, picture, text).draw_cell_alone(at, hovered);
}

std::expected<void, WeaponPanelError> draw_weapon_panel_name_line(const WeaponPanelPictureScene& scene,
                                                                  const WeaponPanelLook& look,
                                                                  renderer::IndexedSurface& picture, TextDriver& text,
                                                                  PanelCellAt at) {
    return Painter(scene, look, picture, text).draw_name_line_alone(at);
}

}  // namespace wh::renderer::match_view
