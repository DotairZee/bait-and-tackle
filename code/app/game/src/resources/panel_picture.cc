// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/panel_picture.hh>

#include <resources/picture_enlarger.hh>

#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/controls/focus/focus_stack.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/game/match/match_look.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/ids/teams.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/hud_art.hh>
#include <wh/renderer/list/image_id.hh>
#include <wh/renderer/match_view/hud/weapon_panel.hh>
#include <wh/renderer/match_view/hud/weapon_panel_picture.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/renderer/raster/image_view.hh>
#include <wh/renderer/raster/indexed_surface.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace wh::game {

namespace {

namespace match_view = renderer::match_view;

// The panel picture's size.
constexpr std::int32_t PICTURE_WIDTH = 412;
constexpr std::int32_t PICTURE_HEIGHT = 480;
// The panel's hatch: the bank's colour nearest RGB(32, 32, 32).
constexpr assets::Rgb HATCH_COLOUR{.red = 32, .green = 32, .blue = 32};
// The panel's function-key labels, after its first group.
constexpr std::array<std::string_view, PANEL_GROUP_COUNT - 1> FUNCTION_KEYS{"F1", "F2", "F3", "F4",  "F5",  "F6",
                                                                            "F7", "F8", "F9", "F10", "F11", "F12"};
// The label of a Bait & Tackle match's rows of its own weapons.
constexpr std::string_view BT_ROWS_LABEL = "B&T";
// The panel's colours start at the UI colours' second.
constexpr std::size_t FIRST_PANEL_COLOUR = 1;
constexpr std::size_t PALETTE_SIZE = 256;

// Each of PANEL_SIZES in PictureEnlarger's sixteenths.
constexpr std::array<std::int32_t, PANEL_SIZES.size()> SIZE_SIXTEENTHS{16, 24, 32};
constexpr std::int32_t MOST_SIXTEENTHS = SIZE_SIXTEENTHS.back();

// The panel's `width` by `height` pixels as large as `room` wants them, less
// where its view hasn't the space, but never less than WA's size.
std::int32_t sixteenths_for(std::int32_t width, std::int32_t height, const PanelRoom& room) {
    const auto most = [](std::int32_t space, std::int32_t side) {
        return side > 0 ? (space * PictureEnlarger::WHOLE) / side : MOST_SIXTEENTHS;
    };
    const std::int32_t wanted = SIZE_SIXTEENTHS.at(std::to_underlying(room.size));
    const std::int32_t fits = std::min(most(room.width - match_view::WEAPON_PANEL_FROM_RIGHT, width),
                                       most(room.height - match_view::WEAPON_PANEL_FROM_BOTTOM, height));
    return std::max(std::min(wanted, fits), PictureEnlarger::WHOLE);
}

// A place in the panel, 16.16, on the panel drawn larger.
std::int32_t place_on_larger(std::int32_t place, std::int32_t sixteenths) {
    return static_cast<std::int32_t>(std::int64_t{place} * sixteenths / PictureEnlarger::WHOLE);
}

std::optional<renderer::ImageView> view_if_there(const std::optional<assets::Image>& image) {
    if (!image) {
        return std::nullopt;
    }

    return renderer::view_of(*image);
}

// What each palette index is in the sprites' bank, as the labels' greying
// reads it.
std::array<match_view::IndexShade, PALETTE_SIZE> shades_of(const assets::PaletteRegistry* sprites) {
    std::array<match_view::IndexShade, PALETTE_SIZE> shades{};
    if (sprites == nullptr) {
        return shades;
    }

    for (std::size_t index = sprites->first_index(); index <= sprites->last_index(); ++index) {
        const auto at = static_cast<std::uint8_t>(index);
        if (sprites->in_use(at)) {
            shades.at(index) =
                sprites->colour(at) == assets::Rgb{} ? match_view::IndexShade::BLACK : match_view::IndexShade::LIT;
        }
    }

    return shades;
}

// A cell's weapon, none off the grid.
ids::Weapon weapon_at(const controls::WeaponGrid& grid, controls::PanelCell cell) {
    if (cell.column < 0 || cell.row < 0 ||
        cell.column >= std::min(grid.column_count, controls::WeaponGrid::MOST_COLUMNS) || cell.row >= grid.row_count ||
        static_cast<std::size_t>(cell.row) >= grid.cells.size()) {
        return ids::Weapon::NONE;
    }

    return grid.cells.at(static_cast<std::size_t>(cell.row)).at(static_cast<std::size_t>(cell.column));
}

// The alliance the panel shows, when the match has one there.
std::optional<std::size_t> shown_alliance(const sim::MatchState& match, const controls::WeaponPanel& panel) {
    const std::int32_t alliance = panel.alliance();
    if (alliance < 0 || static_cast<std::size_t>(alliance) >= match.data.teams.inventories.size()) {
        return std::nullopt;
    }

    return static_cast<std::size_t>(alliance);
}

}  // namespace

PanelPicture::PanelPicture(const PanelPictureLook& look)
    : ui_(look.ui)
    , weapon_names_(look.weapon_names)
    , line_height_(look.line_height)
    , picture_(PICTURE_WIDTH, PICTURE_HEIGHT)
    , enlarger_(look.sprites) {
    labels_.front() = look.util_label;
    std::ranges::copy(FUNCTION_KEYS, std::next(labels_.begin()));
    labels_.back() = BT_ROWS_LABEL;
    if (look.art != nullptr) {
        const auto views = [](const renderer::WeaponIconPictures& icon) {
            return match_view::WeaponIcons{.plain = view_if_there(icon.low), .hovered = view_if_there(icon.high)};
        };
        std::ranges::transform(look.art->weapons, std::back_inserter(icons_), views);
        crafting_icons_ = icons_;
        crafting_icons_.at(ids::weapon_index(ids::Weapon::DOUBLE_TIME)) = views(look.art->crafting.double_time);
        crafting_icons_.at(ids::weapon_index(ids::Weapon::CRATE_SHOWER)) = views(look.art->crafting.crate_shower);
        std::ranges::transform(look.art->parts, parts_.begin(), view_if_there);
    }

    look_.colours = std::span(ui_).subspan(FIRST_PANEL_COLOUR);
    if (look.sprites != nullptr) {
        if (const auto nearest = look.sprites->find_nearest(HATCH_COLOUR)) {
            look_.hatch = nearest->index;
        }
    }

    look_.group_labels = labels_;
    look_.icons = icons_;
    look_.shades = shades_of(look.sprites);
}

std::size_t PanelPicture::find_alliance_colours(const sim::MatchState& match, const controls::WeaponPanel& panel) {
    // Each alliance's colour number, its last team's.
    alliance_colours_.fill(-1);
    const sim::Settings& settings = match.settings;
    const std::size_t teams = std::min<std::size_t>(settings.team_count, settings.roster.size());
    for (std::size_t team = 0; team < teams; ++team) {
        const auto alliance = static_cast<std::size_t>(static_cast<std::uint8_t>(settings.roster.at(team).alliance));
        if (alliance < alliance_colours_.size()) {
            alliance_colours_.at(alliance) = ids::colour_entry(settings.roster.at(team).speech_bank);
        }
    }

    const auto active = static_cast<std::size_t>(
        std::clamp<std::int32_t>(panel.active_count(), 0, static_cast<std::int32_t>(active_colours_.size())));
    for (std::size_t index = 0; index < active; ++index) {
        const std::int32_t alliance = panel.active_alliance(static_cast<std::int32_t>(index));
        active_colours_.at(index) = alliance >= 0 && static_cast<std::size_t>(alliance) < alliance_colours_.size()
                                        ? alliance_colours_.at(static_cast<std::size_t>(alliance))
                                        : -1;
    }

    return active;
}

match_view::WeaponPanelPictureScene PanelPicture::picture_scene(const sim::MatchState& match,
                                                                const controls::WeaponPanel& panel) {
    look_.select_worm_super = match.setup.select_worm_super != 0;
    const std::size_t active = find_alliance_colours(match, panel);
    pages_ = panel_pages(controls::PanelTab::WEAPONS);
    const controls::WeaponGrid& grid = panel.grid();
    unusable_.fill(false);
    if (shown_alliance(match, panel)) {
        for (const auto& row : grid.cells) {
            for (const ids::Weapon weapon : row) {
                const std::size_t at = ids::weapon_index(weapon);
                if (weapon != ids::Weapon::NONE && at < unusable_.size()) {
                    unusable_.at(at) = panel.unusable(match, weapon);
                }
            }
        }
    }

    const bool own = panel.matches_own_alliance(match);
    return {.width = panel.width(),
            .height = panel.height(),
            .line_height = line_height_,
            .column_count = grid.column_count,
            .row_count = grid.row_count,
            .own_column = grid.own_column,
            .cells = grid.cells,
            .row_groups = grid.row_groups,
            .pages = std::span(pages_).first(panel.crafting() ? pages_.size() : 0),
            .grid_top = panel.crafting() ? controls::CraftingTab::TABS_HEIGHT : 0,
            .multiple_alliances = panel.multiple_alliances(),
            .shown_alliance = panel.alliance_index(),
            .alliance_colours = std::span(active_colours_).first(active),
            .tab_pitch = panel.tab_pitch(),
            .own_alliance = own,
            .unusable = unusable_,
            .name_line_open = own};
}

std::optional<match_view::WeaponPanelError> PanelPicture::draw_crafting(const sim::MatchState& match,
                                                                        const controls::WeaponPanel& panel,
                                                                        match_view::TextDriver& text) {
    const auto active = std::span(active_colours_).first(find_alliance_colours(match, panel));
    match_view::CraftingPanelScene scene = crafting_scene(match, panel, weapon_names_, line_height_, active);
    if (crafting_ == scene) {
        return std::nullopt;
    }

    crafting_ = std::move(scene);
    redrawn_ = true;
    const auto drawn = match_view::draw_crafting_panel(*crafting_, look_, parts_, picture_, text);
    return drawn ? std::nullopt : std::optional(drawn.error());
}

std::optional<match_view::WeaponPanelError> PanelPicture::redraw(const sim::MatchState& match,
                                                                 const controls::WeaponPanel& panel,
                                                                 std::span<const controls::PanelRedraw> redraws,
                                                                 match_view::TextDriver& text) {
    std::optional<match_view::WeaponPanelError> refused;
    if (!redraws.empty()) {
        redrawn_ = true;
        match_view::WeaponPanelPictureScene scene = picture_scene(match, panel);
        const auto keep = [&refused](const std::expected<void, match_view::WeaponPanelError>& drawn) {
            if (!drawn && !refused) {
                refused = drawn.error();
            }
        };

        for (const controls::PanelRedraw& redraw : redraws) {
            if (std::holds_alternative<controls::GridRedrawn>(redraw)) {
                keep(match_view::draw_weapon_panel_grid(scene, look_, picture_, text));
            } else if (const auto* cell = std::get_if<controls::CellRedrawn>(&redraw)) {
                keep(match_view::draw_weapon_panel_cell(
                    scene, look_, picture_, text, {.column = cell->cell.column, .row = cell->cell.row}, cell->hovered));
            } else {
                // The named cell's weapon: its short name, and its delay and
                // count in the alliance shown.
                const controls::PanelCell named = std::get<controls::NameLineRedrawn>(redraw).cell;
                const ids::Weapon weapon = weapon_at(panel.grid(), named);
                const std::size_t at = ids::weapon_index(weapon);
                scene.hovered_name = at < weapon_names_.size() ? weapon_names_[at] : bt_weapon_name(weapon);
                scene.hovered_delay = 0;
                scene.hovered_count = 0;
                if (const auto alliance = shown_alliance(match, panel); alliance && at < ids::ALL_WEAPON_COUNT) {
                    scene.hovered_delay = sim::stock_delay(match, *alliance, weapon);
                    scene.hovered_count = sim::stock_count(match, *alliance, weapon);
                }

                keep(match_view::draw_weapon_panel_name_line(scene, look_, picture_, text,
                                                             {.column = named.column, .row = named.row}));
            }
        }
    }

    return refused;
}

std::optional<match_view::WeaponPanelError> PanelPicture::follow(const sim::MatchState& match,
                                                                 controls::WeaponPanel& panel,
                                                                 const controls::FocusStack& pointer,
                                                                 match_view::TextDriver& text) {
    const std::vector<controls::PanelRedraw> redraws = panel.take_redraws();
    look_.icons = panel.crafting() ? crafting_icons_ : icons_;
    std::optional<match_view::WeaponPanelError> refused;
    if (panel.tab() == controls::PanelTab::CRAFTING) {
        refused = draw_crafting(match, panel, text);
    } else {
        crafting_.reset();
        refused = redraw(match, panel, redraws, text);
    }

    holders_.assign(pointer.holders().begin(), pointer.holders().end());
    slide_target_ = panel.slide_target();
    const std::int32_t team = panel.team();
    const sim::Settings& settings = match.settings;
    std::uint8_t team_slot = 0;
    if (team > 0 && static_cast<std::size_t>(team) <= settings.roster.size()) {
        team_slot = settings.roster.at(static_cast<std::size_t>(team - 1)).speech_bank;
    }

    scene_ = match_view::WeaponPanelScene{.slide = panel.slide(),
                                          .width = panel.width(),
                                          .height = panel.height(),
                                          .place = panel.place().value(),
                                          .pointer_stack = holders_,
                                          .cursor_x = panel.cursor_x(),
                                          .cursor_y = panel.cursor_y(),
                                          .cursor_shown = panel.open(),
                                          .team = team,
                                          .team_slot = team_slot};
    return refused;
}

std::optional<match_view::WeaponPanelScene> PanelPicture::scene(renderer::ImageId image, const PanelRoom& room) {
    if (!scene_) {
        return std::nullopt;
    }

    match_view::WeaponPanelScene shown = *scene_;
    shown.image = image;
    const std::int32_t sixteenths = sixteenths_for(shown.width, shown.height, room);
    const bool changed = std::exchange(redrawn_, false) || sixteenths != sixteenths_;
    sixteenths_ = sixteenths;
    if (sixteenths == PictureEnlarger::WHOLE) {
        larger_.reset();
        return shown;
    }

    if (!larger_) {
        larger_.emplace(PictureEnlarger::side(PICTURE_WIDTH, MOST_SIXTEENTHS),
                        PictureEnlarger::side(PICTURE_HEIGHT, MOST_SIXTEENTHS));
    }

    if (changed) {
        enlarger_.draw(picture_, shown.width, shown.height, sixteenths, *larger_);
    }

    shown.width = PictureEnlarger::side(shown.width, sixteenths);
    shown.height = PictureEnlarger::side(shown.height, sixteenths);
    shown.cursor_x = place_on_larger(shown.cursor_x, sixteenths);
    shown.cursor_y = place_on_larger(shown.cursor_y, sixteenths);
    return shown;
}

}  // namespace wh::game
