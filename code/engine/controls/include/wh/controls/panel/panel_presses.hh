// SPDX-License-Identifier: GPL-3.0-or-later
// What the controls of a front end's own weapon panel ask of it: the PANEL
// actions' presses. WA.exe's panel has none.
#pragma once

#include <wh/controls/actions/action_reader.hh>
#include <wh/controls/devices/devices.hh>

#include <cstdint>

namespace wh::controls {

struct PanelPresses {
    std::int32_t columns = 0;  // the lit cell moved
    std::int32_t rows = 0;
    bool crafting = false;  // the other tab, in a match with crafting on
    bool pick = false;
};

// Those of the frame; `crafting` whether the panel has its tabs.
[[nodiscard]] PanelPresses read_panel(ActionReader& reader, Devices& devices, bool crafting);

}  // namespace wh::controls
