// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/crafting_picture.hh>

#include <resources/crafting_words.hh>

#include <wh/controls/panel/crafting_tab.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/renderer/match_view/hud/board_text.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

namespace wh::game {

namespace {

namespace match_view = renderer::match_view;
using controls::CraftingTab;
using controls::PanelCell;
using sim::CraftAction;
using sim::CraftRefusal;

constexpr std::array<std::string_view, CraftingTab::TABS> PAGE_NAMES{"Weapons", "Crafting"};
constexpr std::array<std::string_view, CraftingTab::BUTTONS> BUTTON_NAMES{"Craft", "Dismantle"};
constexpr std::array<CraftAction, CraftingTab::BUTTONS> BUTTON_ACTIONS{CraftAction::MAKE, CraftAction::BREAK_DOWN};
constexpr auto FIRST_PART = CraftingTab::TABS;

match_view::PanelBoxAt box_at(const controls::PanelBox& box) {
    return {.left = box.left, .top = box.top, .width = box.width, .height = box.height};
}

std::string part_name(std::size_t part) {
    return std::string(match_view::crafting_part_name(static_cast<sim::CraftingPart>(part)));
}

// The parts of `counts` there are any of, against those there are.
std::vector<match_view::CraftingCount> counts_of(const sim::PartCounts& counts, const sim::PartCounts& have) {
    std::vector<match_view::CraftingCount> shown;
    for (std::size_t part = 0; part < counts.size(); ++part) {
        if (counts.at(part) > 0) {
            shown.push_back({.part = part, .count = counts.at(part), .too_few = have.at(part) < counts.at(part)});
        }
    }

    return shown;
}

// What a team of this machine's sees of its bench.
class Bench {
public:
    Bench(const sim::MatchState& match, const controls::WeaponPanel& panel, std::span<const std::string_view> names)
        : match_(match)
        , tab_(panel.crafting_tab())
        , names_(names)
        , alliance_(static_cast<std::size_t>(panel.alliance()))
        , bench_(*sim::bench_of(match, tab_.team()))
        , waiting_(panel.order_waits()) {}

    [[nodiscard]] const sim::CraftingBench& bench() const { return bench_; }

    [[nodiscard]] std::string name(ids::Weapon kind) const {
        const std::size_t at = ids::weapon_index(kind);
        return std::string(at < names_.size() ? names_[at] : bt_weapon_name(kind));
    }

    [[nodiscard]] std::int32_t held(ids::Weapon kind) const { return sim::stock_count(match_, alliance_, kind); }

    [[nodiscard]] std::string held_text(ids::Weapon kind) const {
        const std::int32_t count = held(kind);
        return count > 0 ? std::format("x{}", count) : std::string();
    }

    [[nodiscard]] CraftRefusal refusal(CraftAction action, ids::Weapon kind) const {
        return sim::craft_refusal(match_, {.team = tab_.team(), .action = action, .weapon = kind});
    }

    [[nodiscard]] bool takes(CraftAction action, ids::Weapon kind) const {
        return !waiting_ && refusal(action, kind) == CraftRefusal::NONE;
    }

    [[nodiscard]] bool waiting() const { return waiting_; }

    [[nodiscard]] match_view::CraftingCell cell(ids::Weapon kind, const controls::PanelBox& box, bool chosen,
                                                bool hovered) const {
        return {.box = box_at(box),
                .kind = kind,
                .chosen = chosen,
                .hovered = hovered,
                .off = !takes(CraftAction::MAKE, kind) && !takes(CraftAction::BREAK_DOWN, kind),
                .making = bench_.making == kind};
    }

    [[nodiscard]] match_view::CraftingButton button(std::size_t index, bool hovered) const {
        const CraftAction action = BUTTON_ACTIONS.at(index);
        const ids::Weapon kind = tab_.chosen();
        const bool makes = action == CraftAction::MAKE;
        const sim::PartCounts parts =
            (makes ? sim::recipe_of(kind) : sim::parts_from(kind)).value_or(sim::PartCounts{});
        const CraftRefusal refused = refusal(action, kind);
        return {.box = box_at(tab_.button_box(static_cast<std::int32_t>(index))),
                .label = std::string(BUTTON_NAMES.at(index)),
                .parts = counts_of(parts, makes ? bench_.parts : parts),
                .hovered = hovered,
                .off = !takes(action, kind),
                .note_box = box_at(tab_.note_box(static_cast<std::int32_t>(index))),
                .note = std::string(makes ? craft_note(refused) : dismantle_note(refused))};
    }

private:
    const sim::MatchState& match_;
    const CraftingTab& tab_;
    std::span<const std::string_view> names_;
    std::size_t alliance_;
    const sim::CraftingBench& bench_;
    bool waiting_;
};

}  // namespace

PanelPages panel_pages(controls::PanelTab shown) {
    PanelPages pages{};
    for (std::size_t tab = 0; tab < pages.size(); ++tab) {
        pages.at(tab) = {.name = PAGE_NAMES.at(tab),
                         .tab = box_at(CraftingTab::tab_box(static_cast<std::int32_t>(tab))),
                         .shown = static_cast<controls::PanelTab>(tab) == shown};
    }

    return pages;
}

match_view::CraftingPanelScene crafting_scene(const sim::MatchState& match, const controls::WeaponPanel& panel,
                                              std::span<const std::string_view> names, std::int32_t line_height,
                                              std::span<const std::int32_t> colours) {
    const CraftingTab& tab = panel.crafting_tab();
    const PanelCell cursor = panel.hovered_cell();
    const auto over = [&cursor](std::int32_t row, std::int32_t column) {
        return cursor == PanelCell{.column = column, .row = row};
    };
    const PanelPages pages = panel_pages(controls::PanelTab::CRAFTING);
    match_view::CraftingPanelScene scene{
        .width = panel.width(),
        .height = panel.height(),
        .line_height = line_height,
        .pages = {pages.begin(), pages.end()},
        .hovered_page = cursor.row == CraftingTab::TAB_ROW && cursor.column < CraftingTab::TABS ? cursor.column : -1,
        .grid_top = CraftingTab::TABS_HEIGHT,
        .columns = CraftingTab::COLUMNS,
        .named = {.box = box_at(tab.name_box())},
        .chosen = {.box = box_at(tab.about_box())},
        .status = {.box = box_at(tab.status_box())},
        .multiple_alliances = panel.multiple_alliances(),
        .shown_alliance = panel.alliance_index(),
        .hovered_alliance = cursor.row == CraftingTab::ALLIANCE_ROW ? cursor.column : -1,
        .tab_pitch = panel.tab_pitch(),
        .alliance_colours = {colours.begin(), colours.end()}};
    // A spectator has no team, and its tab nothing.
    if (tab.bases().empty()) {
        return scene;
    }

    const Bench bench(match, panel, names);
    for (std::size_t part = 0; part < sim::CRAFTING_PARTS; ++part) {
        const auto at = static_cast<std::int32_t>(part);
        const std::int32_t count = bench.bench().parts.at(part);
        scene.parts.push_back({.box = box_at(CraftingTab::part_box(at)), .held = {.part = part, .count = count}});
        if (over(CraftingTab::TAB_ROW, FIRST_PART + at)) {
            scene.named.text = part_name(part);
            scene.named.end = std::format("x{}", count);
        }
    }

    const auto name_cell = [&](ids::Weapon kind) {
        scene.named.text = bench.name(kind);
        scene.named.end = bench.held_text(kind);
    };
    const auto bases = static_cast<std::int32_t>(tab.bases().size());
    scene.rows = (bases + CraftingTab::COLUMNS - 1) / CraftingTab::COLUMNS;
    for (std::int32_t index = 0; index < bases; ++index) {
        const ids::Weapon kind = tab.bases().at(static_cast<std::size_t>(index));
        const bool hovered = over(index / CraftingTab::COLUMNS, index % CraftingTab::COLUMNS);
        match_view::CraftingCell cell =
            bench.cell(kind, CraftingTab::base_box(index), kind == tab.family().front(), hovered);
        // Lit too for what the bench does with those crafted after it.
        for (const ids::Weapon crafted : tab.family_of(match, kind)) {
            const match_view::CraftingCell after = bench.cell(crafted, {}, false, false);
            cell.off = cell.off && after.off;
            cell.making = cell.making || after.making;
        }

        scene.weapons.push_back(cell);
        if (hovered) {
            name_cell(kind);
        }
    }

    for (std::size_t index = 0; index < tab.family().size(); ++index) {
        const ids::Weapon kind = tab.family().at(index);
        const auto at = static_cast<std::int32_t>(index);
        const bool hovered = over(CraftingTab::FAMILY_ROW, at);
        scene.family.push_back(bench.cell(kind, tab.family_box(at), kind == tab.chosen(), hovered));
        if (hovered) {
            name_cell(kind);
        }
    }

    for (std::size_t button = 0; button < BUTTON_NAMES.size(); ++button) {
        scene.buttons.push_back(bench.button(button, over(CraftingTab::BUTTON_ROW, static_cast<std::int32_t>(button))));
    }

    scene.chosen.text = bench.name(tab.chosen());
    scene.chosen.end = bench.held_text(tab.chosen());
    scene.about = crafted_about(tab.chosen());
    scene.status.text =
        bench_status(match.setup.bt.crafting.pace, bench.bench(), bench.name(bench.bench().making), bench.waiting());
    return scene;
}

}  // namespace wh::game
