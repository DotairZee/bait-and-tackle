// SPDX-License-Identifier: GPL-3.0-or-later
// The benches' orders as the engine keeps and sends them (Engine::request_craft).
#pragma once

#include <wh/sim/command.hh>
#include <wh/sim/crafting/craft_order.hh>

namespace wh::match_engine {

// `order` as one of a step's commands.
[[nodiscard]] sim::Command order_command(const sim::CraftOrder& order);

}  // namespace wh::match_engine
