// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's script at run time: the event queue, one entry at a time as
// the turns come, and the setup queue, step after step until one waits.
// Neither runs once the round's end has been decided.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/messages/status_line.hh>
#include <wh/sim/state/manager.hh>

#include <array>
#include <cstdint>

namespace wh::sim {

// The event queue's step, between turns: entries for turns already past are
// passed over; the first for this turn runs, and the queue moves past it
// once it has (a place the match picks may not be found, and it is tried
// again later). True when an entry ran.
bool run_event_step(Manager& manager, MatchDelivery& delivery);

// The setup queue: its steps run in order while the flag is clear, until one
// waits or cannot run yet. Returns the steps run.
std::int32_t run_setup_queue(Manager& manager, MatchDelivery& delivery);

// The words of a SCRIPT_TEXT line, from its entry; empty for any other line.
[[nodiscard]] std::array<std::uint8_t, 128> script_text_of(const MatchState& match, const LineText& text);

}  // namespace wh::sim
