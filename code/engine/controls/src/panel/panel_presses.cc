// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/controls/panel/panel_presses.hh>

#include <wh/controls/actions/action.hh>

namespace wh::controls {

PanelPresses read_panel(ActionReader& reader, Devices& devices, bool crafting) {
    const auto pressed = [&](Action action) { return reader.pressed(devices, action); };
    const auto way = [&](Action forward, Action back) { return (pressed(forward) ? 1 : 0) - (pressed(back) ? 1 : 0); };
    return {.columns = way(Action::PANEL_RIGHT, Action::PANEL_LEFT),
            .rows = way(Action::PANEL_DOWN, Action::PANEL_UP),
            .crafting = crafting && pressed(Action::PANEL_CRAFTING),
            .pick = pressed(Action::PANEL_PICK)};
}

}  // namespace wh::controls
