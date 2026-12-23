// SPDX-License-Identifier: GPL-3.0-or-later
// The rows that say which of Bait & Tackle's vehicles and mounted guns are on
// a match's map: Match setup's window of them, opened from its Map window, and
// the lobby's, which show the same rows.
#pragma once

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <optional>
#include <string>
#include <string_view>

namespace wh::app {

// What the row that opens the window asks for, and its DONE.
inline constexpr std::string_view OPEN_VEHICLES_ACTION = "vehicles:open";
inline constexpr std::string_view CLOSE_VEHICLES_ACTION = "vehicles:close";
// The window's first row.
inline constexpr std::string_view VEHICLE_COUNT_ID = "vehicle-count";

// The setup after `action`, or nothing when it is no step of the rows:
// "vehicles:", then "count", "guns" or "drops" with ":up" or ":down", which go
// round at the ends; "kind:" with a VehicleKind, which leaves the kind out or
// takes it back; and "usual", which has them as Worms W.M.D's matches do.
[[nodiscard]] std::optional<sim::VehicleSetup> vehicles_after(const sim::VehicleSetup& setup, std::string_view action);

// The setup in a row's few words: "None", "3 vehicles, 2 guns", "Dropped only".
[[nodiscard]] std::string vehicles_text(const sim::VehicleSetup& setup);

// What the rows show: `vehicles` (vehicles_text); `vehicle_count`,
// `gun_count` and `vehicle_drops`; and for each kind `vehicle_kind_0` and on,
// "On" or "Off".
[[nodiscard]] rmlui::PageValues vehicle_values(const sim::VehicleSetup& setup);

}  // namespace wh::app
