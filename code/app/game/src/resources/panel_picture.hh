// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <resources/crafting_picture.hh>
#include <resources/picture_enlarger.hh>

#include <wh/assets/pictures/palette_registry.hh>
#include <wh/controls/focus/focus_stack.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/game/match/match_look.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/hud_art.hh>
#include <wh/renderer/art/ui_palette.hh>
#include <wh/renderer/list/image_id.hh>
#include <wh/renderer/match_view/hud/crafting_panel_picture.hh>
#include <wh/renderer/match_view/hud/weapon_panel.hh>
#include <wh/renderer/match_view/hud/weapon_panel_picture.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/renderer/raster/indexed_surface.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace wh::game {

// The function-key groups' labels: the utilities' first, then F1 to F12.
inline constexpr std::size_t PANEL_GROUP_COUNT = 13;

// What the weapon panel's picture looks like in a round: the UI colours, the
// sprites' bank, which gives the hatch and the labels' greying, the weapons'
// icons and short names, the utilities' row's label and font 15's line.
struct PanelPictureLook {
    renderer::UiPalette ui{};
    const assets::PaletteRegistry* sprites = nullptr;
    const renderer::PanelArt* art = nullptr;
    std::string_view util_label{};
    // By weapon kind; they outlive the picture.
    std::span<const std::string_view> weapon_names{};
    std::int32_t line_height = 0;
};

// The view the panel is drawn on, in its pixels, and how large it is wanted.
struct PanelRoom {
    PanelSize size = PanelSize::SMALL;
    std::int32_t width = 0;
    std::int32_t height = 0;
};

// The weapon panel's picture in a match this machine plays, which WA keeps for
// it (412 by 480), drawn as WA draws it while the panel is used (wh-controls'
// PanelRedraw), and what a frame draws of the panel. In a match with crafting on
// it has the crafting tab's picture while the panel shows that, drawn anew
// whenever something in it is another.
class PanelPicture {
public:
    explicit PanelPicture(const PanelPictureLook& look);
    // Its look points into its own colours, labels and icons.
    PanelPicture(const PanelPicture&) = delete;
    PanelPicture(PanelPicture&&) = delete;
    PanelPicture& operator=(const PanelPicture&) = delete;
    PanelPicture& operator=(PanelPicture&&) = delete;
    ~PanelPicture() = default;

    // The panel after a frame's keys: what WA redrew of the picture since,
    // drawn now from the panel and the match in `text`; and the frame's
    // panel and the pointer's places from the top. The first refusal of the
    // redraws, if any: WA goes on.
    [[nodiscard]] std::optional<renderer::match_view::WeaponPanelError> follow(const sim::MatchState& match,
                                                                               controls::WeaponPanel& panel,
                                                                               const controls::FocusStack& pointer,
                                                                               renderer::match_view::TextDriver& text);

    // What the frame draws, the picture by `image`, as large as `room` wants
    // it and has the space for, but never smaller than WA's; none before the
    // first follow. The pointer moves over a larger panel as far as over
    // WA's, by its cells, so the panel's own pixels stay WA's.
    [[nodiscard]] std::optional<renderer::match_view::WeaponPanelScene> scene(renderer::ImageId image,
                                                                              const PanelRoom& room);

    // The panel's slide target, which the teams' strips slide by.
    [[nodiscard]] std::int32_t slide_target() const { return slide_target_; }

    // The picture as WA draws it.
    [[nodiscard]] const renderer::IndexedSurface& picture() const { return picture_; }

    // The picture as the last scene shows it: larger, or WA's own.
    [[nodiscard]] const renderer::IndexedSurface& shown_picture() const { return larger_ ? *larger_ : picture_; }

private:
    // The alliances' colours into active_colours_, and how many there are.
    [[nodiscard]] std::size_t find_alliance_colours(const sim::MatchState& match, const controls::WeaponPanel& panel);
    // What WA redrew of its picture, drawn.
    [[nodiscard]] std::optional<renderer::match_view::WeaponPanelError> redraw(
        const sim::MatchState& match, const controls::WeaponPanel& panel,
        std::span<const controls::PanelRedraw> redraws, renderer::match_view::TextDriver& text);
    // The crafting tab, drawn where it is another than the last.
    [[nodiscard]] std::optional<renderer::match_view::WeaponPanelError> draw_crafting(
        const sim::MatchState& match, const controls::WeaponPanel& panel, renderer::match_view::TextDriver& text);
    [[nodiscard]] renderer::match_view::WeaponPanelPictureScene picture_scene(const sim::MatchState& match,
                                                                              const controls::WeaponPanel& panel);

    renderer::UiPalette ui_{};
    renderer::match_view::WeaponPanelLook look_;
    // Each group's label, Bait & Tackle's rows' last.
    std::array<std::string_view, PANEL_GROUP_COUNT + 1> labels_{};
    std::vector<renderer::match_view::WeaponIcons> icons_;
    // With crafting on, the two utilities' too that WA has no icon for.
    std::vector<renderer::match_view::WeaponIcons> crafting_icons_;
    std::array<std::optional<renderer::ImageView>, renderer::CRAFTING_PART_COUNT> parts_{};
    PanelPages pages_{};
    // The crafting tab as it is drawn, while it is what is.
    std::optional<renderer::match_view::CraftingPanelScene> crafting_;
    std::span<const std::string_view> weapon_names_;
    std::int32_t line_height_ = 0;
    // Each alliance's colour number: its last team's roster byte.
    std::array<std::int32_t, controls::WeaponPanel::MAX_ALLIANCES> alliance_colours_{};
    std::array<std::int32_t, controls::WeaponPanel::MAX_ALLIANCES> active_colours_{};
    std::array<bool, ids::ALL_WEAPON_COUNT> unusable_{};
    renderer::IndexedSurface picture_;
    PictureEnlarger enlarger_;
    // The picture drawn larger, in PictureEnlarger's sixteenths, none at WA's
    // size; and whether WA's was redrawn since.
    std::optional<renderer::IndexedSurface> larger_;
    std::int32_t sixteenths_ = PictureEnlarger::WHOLE;
    bool redrawn_ = false;
    std::optional<renderer::match_view::WeaponPanelScene> scene_;
    std::vector<std::int16_t> holders_;
    std::int32_t slide_target_ = 0;
};

}  // namespace wh::game
