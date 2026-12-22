// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/map_editor_page.hh>

#include <pages/map_files_page.hh>
#include <pages/map_files_window.hh>
#include <pages/match_map_page.hh>

#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/map_edit.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>

#include <spdlog/spdlog.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace wh::app {

namespace {

constexpr std::string_view MAP_ACTION = "mapedit:";
constexpr std::string_view SEED_ACTION = "mapedit:seed:";
constexpr std::string_view NEW_OBJECTS = "new-objects";
constexpr std::string_view GENERATE = "generate";
constexpr std::string_view USE = "use";

struct StepperName {
    MapChange change;
    std::string_view name;
};

constexpr auto STEPPERS = std::to_array<StepperName>({
    {.change = MapChange::TYPE, .name = "type:"},
    {.change = MapChange::SIZE, .name = "size:"},
    {.change = MapChange::THEME, .name = "theme:"},
    {.change = MapChange::BRIDGES, .name = "bridges:"},
    {.change = MapChange::OBJECTS, .name = "objects:"},
    {.change = MapChange::BORDER, .name = "border:"},
});

// In game::LandscapeType's order.
constexpr std::array<std::string_view, game::LANDSCAPE_TYPES> TYPE_NAMES{
    "Single island", "Two islands",  "Low island",  "Valley", "Cave",   "Tunnels", "Funnel",
    "Open cavern",   "Many islands", "Sky islands", "Forts",  "Towers", "Flat",    "Random"};

// In game::LandscapeSize's order.
constexpr std::array<std::string_view, game::LANDSCAPE_SIZES> SIZE_NAMES{"Auto", "Small", "Classic", "Large",
                                                                         "Huge", "Giant", "Wide",    "Tall"};

std::string_view size_name(game::LandscapeSize size) { return SIZE_NAMES.at(static_cast<std::size_t>(size)); }

// The map's size in pixels.
std::string extent_text(const game::MapEdit& edit) {
    if (const auto& picture = edit.picture()) {
        return std::format("{} x {}", picture->width, picture->height);
    }

    const game::LandscapeExtent extent = game::landscape_extent(edit.fitted());
    return std::format("{} x {}", extent.width, extent.height);
}

// The map's own percent: the one it came with, until its frame is stepped.
std::string percent_text(std::int32_t percent) { return std::format("{} %", percent); }

std::optional<match_setup::StepWay> way_named(std::string_view name) {
    if (name == "up") {
        return match_setup::StepWay::UP;
    }

    if (name == "down") {
        return match_setup::StepWay::DOWN;
    }

    return std::nullopt;
}

}  // namespace

std::string landscape_type_text(game::LandscapeType type) {
    return std::string(TYPE_NAMES.at(static_cast<std::size_t>(type)));
}

std::string landscape_size_text(game::LandscapeSize size, game::LandscapeSize fitted, std::size_t teams) {
    if (size != game::LandscapeSize::AUTO) {
        return std::string(size_name(size));
    }

    const std::string sized = std::format("{}: {}", size_name(size), size_name(fitted));
    return teams == 0 ? sized : std::format("{}, {} team{}", sized, teams, teams == 1 ? "" : "s");
}

rmlui::PageValues map_editor_values(const game::MapEdit& edit) {
    return {
        {"type", edit.colour() ? std::string("Picture") : landscape_type_text(edit.type())},
        {"land_size",
         edit.colour() ? std::string("Its own") : landscape_size_text(edit.size(), edit.fitted(), edit.crowd().teams)},
        {"extent", extent_text(edit)},
        {"seed", game::seed_text(edit.map())},
        {"seed_refused", false},
        {"colour", edit.colour()},
        {"too_many_colours", edit.too_many_colours()},
        {"unplayable_size", edit.unplayable_size()},
        {"theme", game::theme_name(edit.map().terrain().index)},
        {"bridges", percent_text(edit.map().bridges_percent)},
        {"objects", percent_text(edit.map().objects_percent)},
        {"border", std::string(edit.indestructible_border() ? "On" : "Off")},
    };
}

std::expected<void, std::string> add_map_editor_model(rmlui::UI& ui) {
    rmlui::PageValues values = map_editor_values(game::MapEdit(game::seeded_map(0)));
    values.merge(match_map_values(nullptr));
    values.merge(map_files_values(MapFilesWindow()));
    values.emplace("about", std::string());
    return ui.add_model(MAP_EDITOR_MODEL, values);
}

void show_map_editor(rmlui::UI& ui, const game::MapEdit& edit) {
    for (const auto& [name, value] : map_editor_values(edit)) {
        if (const auto set = ui.set_value(MAP_EDITOR_MODEL, name, value); !set) {
            spdlog::error("the Map editor can't show {}: {}", name, set.error());
        }
    }
}

void show_map_seed_refused(rmlui::UI& ui, bool refused) {
    if (const auto set = ui.set_value(MAP_EDITOR_MODEL, "seed_refused", refused); !set) {
        spdlog::error("the Map editor can't show its seed refused: {}", set.error());
    }
}

std::optional<MapStep> map_step(std::string_view action) {
    if (!action.starts_with(MAP_ACTION)) {
        return std::nullopt;
    }

    const std::string_view asked = action.substr(MAP_ACTION.size());
    if (asked == GENERATE) {
        return MapStep{.change = MapChange::GENERATE, .way = match_setup::StepWay::UP};
    }

    if (asked == NEW_OBJECTS) {
        return MapStep{.change = MapChange::NEW_OBJECTS, .way = match_setup::StepWay::UP};
    }

    if (asked == USE) {
        return MapStep{};
    }

    for (const StepperName& stepper : STEPPERS) {
        if (asked.starts_with(stepper.name)) {
            const auto way = way_named(asked.substr(stepper.name.size()));
            if (!way) {
                return std::nullopt;
            }

            return MapStep{.change = stepper.change, .way = *way};
        }
    }

    return std::nullopt;
}

std::optional<std::string_view> map_seed_typed(std::string_view action) {
    return action.starts_with(SEED_ACTION) ? std::optional(action.substr(SEED_ACTION.size())) : std::nullopt;
}

bool refused_map_change(const game::MapEdit& edit, const MapStep& step) {
    switch (step.change) {
    case MapChange::TYPE:
    case MapChange::SIZE:
    case MapChange::BRIDGES:
    case MapChange::OBJECTS:
        return edit.colour();
    case MapChange::USE:
        return edit.unplayable_size();
    case MapChange::NEW_OBJECTS:
    case MapChange::GENERATE:
    case MapChange::THEME:
    case MapChange::BORDER:
        break;
    }

    return false;
}

bool change_map(game::MapEdit& edit, const MapStep& step) {
    switch (step.change) {
    case MapChange::NEW_OBJECTS:
        edit.step_objects_seed();
        return true;
    case MapChange::TYPE:
        edit.step_type(step.way);
        return true;
    case MapChange::SIZE:
        edit.step_size(step.way);
        return true;
    case MapChange::THEME:
        edit.step_theme(step.way);
        return true;
    case MapChange::BRIDGES:
        edit.step_bridges(step.way);
        return true;
    case MapChange::OBJECTS:
        edit.step_objects(step.way);
        return true;
    case MapChange::BORDER:
        edit.step_border();
        return true;
    case MapChange::GENERATE:
    case MapChange::USE:
        break;
    }

    return false;
}

}  // namespace wh::app
