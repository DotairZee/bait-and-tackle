// SPDX-License-Identifier: GPL-3.0-or-later
// wh::match_engine::TimingPhase -- where an engine's timing report stands
// (command 12): when the last went out, by the clock, and what the next
// carries. A copy of a match given its engine's phase, and the same clock,
// sends its reports in the same steps.
#pragma once

#include <cstdint>

namespace wh::match_engine {

struct TimingPhase {
    std::uint64_t base = 0;     // the clock when the last report went out, or the reports started
    std::int32_t started = 0;   // the reports have started: a local team is in play
    std::int32_t carry = 0;     // the ticks the last report was late by, which the next is due earlier by
    std::int32_t missed = 0;    // the engine frames past one a displayed frame ran since the last report

    friend bool operator==(const TimingPhase&, const TimingPhase&) = default;
};

}  // namespace wh::match_engine
