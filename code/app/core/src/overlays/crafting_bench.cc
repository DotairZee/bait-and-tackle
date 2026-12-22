// SPDX-License-Identifier: GPL-3.0-or-later
#include <overlays/crafting_bench.hh>

#include <pages/crafting_page.hh>

#include <wh/game/match/match.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/ids/weapon.hh>
#include <wh/rmlui/page_layer.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/picture.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/ui/input.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace wh::app {

namespace {

constexpr std::string_view PAGE_NAME = "crafting";

void set_picture(rmlui::UI& ui, std::string_view name, std::optional<game::MenuIcon>&& icon) {
    if (!icon) {
        spdlog::warn("the crafting page has no picture {}", name);
        return;
    }

    game::MenuIcon read = *std::move(icon);
    if (const auto set = ui.set_picture(
            name, rmlui::Picture{.width = read.width, .height = read.height, .rgba = std::move(read.rgba)});
        !set) {
        spdlog::error("the crafting page can't show {}: {}", name, set.error());
    }
}

bool closes(const ui::Event& event) {
    if (const auto* key = std::get_if<ui::KeyChanged>(&event)) {
        return key->down && !key->repeat && (key->key == ui::Key::ESCAPE || key->key == ui::Key::C);
    }

    const auto* pad = std::get_if<ui::ActionChanged>(&event);
    return pad != nullptr && pad->down && (pad->action == ui::UIAction::BACK || pad->action == ui::UIAction::NEXT_TAB);
}

}  // namespace

CraftingBench::CraftingBench(std::filesystem::path page_file) : page_file_(std::move(page_file)) {}

std::expected<void, std::string> CraftingBench::add_model(rmlui::UI& ui) {
    return ui.add_model(CRAFTING_MODEL, empty_crafting_values());
}

void CraftingBench::follow(rmlui::UI& ui, game::Match* match) {
    if (match == nullptr) {
        close(ui);
        return;
    }

    if (const std::optional<std::int32_t> team = match->take_bench(); team && !shown_) {
        team_ = *team;
        open(ui, *match);
    }

    if (!shown_) {
        return;
    }

    const sim::CraftingBench* bench = sim::bench_of(match->state(), team_);
    if (match->end() || bench == nullptr) {
        close(ui);
        return;
    }

    if (asked_ && bench->next_order != *asked_) {
        asked_.reset();
    }

    if (const auto lit = bench_tile_kind(ui.focused(PAGE_NAME))) {
        lit_ = *lit;
    }

    show(ui, *match);
}

void CraftingBench::open(rmlui::UI& ui, game::Match& match) {
    const std::vector<ids::Weapon> kinds = bench_kinds(match.state(), team_);
    if (kinds.empty()) {
        return;
    }

    names_.clear();
    for (std::size_t kind = 0; kind < ids::ALL_WEAPON_COUNT; ++kind) {
        names_.push_back(match.weapon_name(static_cast<ids::Weapon>(kind)));
    }

    for (const ids::Weapon kind : kinds) {
        set_picture(ui, bench_tile_id(kind), match.weapon_icon(kind));
    }

    game::PartIcons parts = game::part_icons();
    for (std::size_t part = 0; part < parts.size(); ++part) {
        set_picture(ui, PART_PICTURES.at(part), std::move(parts.at(part)));
    }

    // It opens on the tile it was left on.
    if (!std::ranges::contains(kinds, lit_)) {
        lit_ = kinds.front();
    }

    asked_.reset();
    values_.clear();
    show(ui, match);
    if (const auto opened = ui.show(PAGE_NAME, page_file_, rmlui::PageLayer::MENU); !opened) {
        spdlog::error("the crafting page doesn't show: {}", opened.error());
        return;
    }

    shown_ = true;
    // The tiles are there once the page has read its values.
    ui.refresh();
    if (!ui.focus(PAGE_NAME, bench_tile_id(lit_))) {
        spdlog::warn("the crafting page opens with nothing lit");
    }
}

void CraftingBench::close(rmlui::UI& ui) {
    if (std::exchange(shown_, false)) {
        ui.hide(PAGE_NAME);
    }
}

void CraftingBench::show(rmlui::UI& ui, const game::Match& match) {
    rmlui::PageValues values = crafting_page_values(
        {.match = match.state(), .team = team_, .lit = lit_, .waiting = asked_.has_value(), .names = names_});
    for (const auto& [name, value] : values) {
        const auto before = values_.find(name);
        if (before != values_.end() && before->second == value) {
            continue;
        }

        if (const auto set = ui.set_value(CRAFTING_MODEL, name, value); !set) {
            spdlog::error("the crafting page can't show {}: {}", name, set.error());
        }
    }

    values_ = std::move(values);
}

bool CraftingBench::apply_input(const ui::Event& event, rmlui::UI& ui) {
    if (!shown_ || !closes(event)) {
        return false;
    }

    close(ui);
    return true;
}

bool CraftingBench::apply_action(std::string_view action, game::Match& match, rmlui::UI& ui) {
    if (!shown_) {
        return false;
    }

    if (action == CLOSE_BENCH_ACTION) {
        close(ui);
        return true;
    }

    const auto order_of = [this](sim::CraftAction wanted) {
        return sim::CraftOrder{.team = team_, .action = wanted, .weapon = lit_};
    };
    if (const auto kind = bench_tile_kind(action)) {
        lit_ = *kind;
        show(ui, match);
        const auto takes = [&](sim::CraftAction wanted) {
            return !asked_ && sim::craft_refusal(match.state(), order_of(wanted)) == sim::CraftRefusal::NONE;
        };
        if (takes(sim::CraftAction::MAKE)) {
            std::ignore = ui.focus(PAGE_NAME, CRAFT_ID);
        } else if (takes(sim::CraftAction::BREAK_DOWN)) {
            std::ignore = ui.focus(PAGE_NAME, DISMANTLE_ID);
        }

        return true;
    }

    const bool makes = action == CRAFT_ID;
    if (!makes && action != DISMANTLE_ID) {
        return false;
    }

    if (asked_) {
        return true;
    }

    const sim::CraftOrder order = order_of(makes ? sim::CraftAction::MAKE : sim::CraftAction::BREAK_DOWN);
    if (match.craft(order) == sim::CraftRefusal::NONE) {
        asked_ = sim::bench_of(match.state(), team_)->next_order;
        spdlog::info("team {} {} {}", team_, makes ? "crafts" : "dismantles", names_.at(ids::weapon_index(lit_)));
        std::ignore = ui.focus(PAGE_NAME, bench_tile_id(lit_));
    }

    return true;
}

}  // namespace wh::app
