// SPDX-License-Identifier: GPL-3.0-or-later
// The windows a game's host opens over its lobby from the Match panel's rows.
#pragma once

#include <cstdint>

namespace wh::app {

enum class LobbyWindow : std::uint8_t {
    MAP,
    SUDDEN_DEATH,
    VEHICLES,
};

}  // namespace wh::app
