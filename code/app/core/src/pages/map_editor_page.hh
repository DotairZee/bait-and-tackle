// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/map_edit.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace wh::app {

// The data model the Map editor (pages/map-editor.rml) reads.
inline constexpr std::string_view MAP_EDITOR_MODEL = "mapedit";

// What the page shows of `edit`: its `theme` ("Forest"), `type` ("Many
// islands", or "Picture" for a colour map), `land_size` ("Large", or "Auto: Large,
// 4 teams"; "Its own" for a colour map) and `extent` ("2880 x 1040"),
// `bridges` and `objects` ("44 %"), `border` ("On" or "Off") and `seed`, as
// game::seed_text writes it; `seed_refused`, false, for the typing to set;
// `colour`, whether it is a colour map, whose type, size, bridges, objects
// and seed are off; `too_many_colours`, whether it has more than 113 colours,
// which using or saving it cuts; and `unplayable_size`, whether it is of a
// size no match plays, which keeps it from being used or saved.
[[nodiscard]] rmlui::PageValues map_editor_values(const game::MapEdit& edit);

// The page's model with the match's first map, no map built
// (match_map_values), and `about`, the name of the lit control, which the
// controls set as they take the focus, so the footer tells about it. Made
// once, before the page shows.
[[nodiscard]] std::expected<void, std::string> add_map_editor_model(rmlui::UI& ui);

void show_map_editor(rmlui::UI& ui, const game::MapEdit& edit);
// Whether what the seed's field holds is no seed, which the footer says.
void show_map_seed_refused(rmlui::UI& ui, bool refused);

// A land's name as the pages show it, of its type and size: "Random" and
// "Auto: Large, 4 teams", the teams left out where there are none.
[[nodiscard]] std::string landscape_type_text(game::LandscapeType type);
[[nodiscard]] std::string landscape_size_text(game::LandscapeSize size, game::LandscapeSize fitted, std::size_t teams);

// What one of the page's controls asks of the map.
enum class MapChange : std::uint8_t {
    TYPE,
    SIZE,
    THEME,
    BRIDGES,
    OBJECTS,
    BORDER,
    // The objects and bridges somewhere new.
    NEW_OBJECTS,
    // The same settings from another seed: the app rolls it.
    GENERATE,
    // The map is the match's.
    USE,
};

struct MapStep {
    MapChange change = MapChange::USE;
    match_setup::StepWay way = match_setup::StepWay::UP;

    bool operator==(const MapStep&) const = default;
};

// The change an action asks for: "mapedit:type:", "mapedit:size:",
// "mapedit:theme:", "mapedit:bridges:", "mapedit:objects:" or
// "mapedit:border:" and "up" or "down"; "mapedit:new-objects",
// "mapedit:generate" or "mapedit:use". None for any other action.
[[nodiscard]] std::optional<MapStep> map_step(std::string_view action);

// The text typed in the seed's field, after "mapedit:seed:". None for any
// other action.
[[nodiscard]] std::optional<std::string_view> map_seed_typed(std::string_view action);

// Whether the step is refused: a colour map's type, size and percents are
// off, as WA.exe's colour mode disables them, and a colour map of a size no
// match plays isn't used.
[[nodiscard]] bool refused_map_change(const game::MapEdit& edit, const MapStep& step);

// The edit as the step leaves it. Whether the step was a change to it;
// GENERATE, which waits for the app's seeds, and USE aren't.
bool change_map(game::MapEdit& edit, const MapStep& step);

}  // namespace wh::app
