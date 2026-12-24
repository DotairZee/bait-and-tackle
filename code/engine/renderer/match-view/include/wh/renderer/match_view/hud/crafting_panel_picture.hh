// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel's picture while it shows its crafting tab, in the panel's
// own look: the pages' tabs and the parts held along the top, a cell for each
// weapon the bench makes, the line naming what is under the cursor, the chosen
// weapon's family with what it is, a button to craft it with its cost and one to
// dismantle it with what comes of it, and how the bench stands. WA has none of
// it.
//
// Where each thing is comes from wh-controls' CraftingTab, and the words from
// the front end; the whole picture is drawn anew when the scene is another.
#pragma once

#include <wh/ids/weapon.hh>
#include <wh/renderer/match_view/hud/panel_pages.hh>
#include <wh/renderer/match_view/hud/weapon_panel_picture.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/renderer/raster/image_view.hh>
#include <wh/renderer/raster/indexed_surface.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace wh::renderer::match_view {

// A weapon's icon, by its icon's box.
struct CraftingCell {
    PanelBoxAt box{};
    ids::Weapon kind = ids::Weapon::NONE;
    bool chosen = false;
    bool hovered = false;
    bool off = false;     // the bench neither makes one now nor takes one apart
    bool making = false;  // on the bench until the team's next turn
    friend bool operator==(const CraftingCell&, const CraftingCell&) = default;
};

// So many of a part (sim::CraftingPart), red where there are too few.
struct CraftingCount {
    std::size_t part = 0;
    std::int32_t count = 0;
    bool too_few = false;
    friend bool operator==(const CraftingCount&, const CraftingCount&) = default;
};

struct CraftingPartHeld {
    PanelBoxAt box{};
    CraftingCount held{};
    friend bool operator==(const CraftingPartHeld&, const CraftingPartHeld&) = default;
};

struct CraftingButton {
    PanelBoxAt box{};
    std::string label{};
    std::vector<CraftingCount> parts{};
    bool hovered = false;
    bool off = false;
    // Why it is off, below it.
    PanelBoxAt note_box{};
    std::string note{};
    friend bool operator==(const CraftingButton&, const CraftingButton&) = default;
};

// A line of text, and what is at its box's right end.
struct CraftingLine {
    PanelBoxAt box{};
    std::string text{};
    std::string end{};
    friend bool operator==(const CraftingLine&, const CraftingLine&) = default;
};

struct CraftingPanelScene {
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::int32_t line_height = 0;  // the names'
    std::vector<PanelPage> pages{};
    std::int32_t hovered_page = -1;
    std::vector<CraftingPartHeld> parts{};
    // The grid's rows, its cells and its columns.
    std::int32_t grid_top = 0;
    std::int32_t rows = 0;
    std::int32_t columns = 0;
    std::vector<CraftingCell> weapons{};
    std::vector<CraftingCell> family{};
    std::vector<CraftingButton> buttons{};
    CraftingLine named{};   // what is under the cursor
    CraftingLine chosen{};  // the chosen one's name, and how many there are
    std::string about{};      // what it does, below its name
    CraftingLine status{};
    // The alliances' tabs, as WeaponPanelPictureScene has them.
    bool multiple_alliances = false;
    std::int32_t shown_alliance = 0;
    std::int32_t hovered_alliance = -1;
    std::int32_t tab_pitch = 0;
    std::vector<std::int32_t> alliance_colours{};
    friend bool operator==(const CraftingPanelScene&, const CraftingPanelScene&) = default;
};

// The parts' pictures, by sim::CraftingPart, 24 by 24 and see-through round
// them.
using CraftingPartPictures = std::span<const std::optional<renderer::ImageView>>;

[[nodiscard]] std::expected<void, WeaponPanelError> draw_crafting_panel(const CraftingPanelScene& scene,
                                                                        const WeaponPanelLook& look,
                                                                        CraftingPartPictures parts,
                                                                        renderer::IndexedSurface& picture,
                                                                        TextDriver& text);

}  // namespace wh::renderer::match_view
