// SPDX-License-Identifier: GPL-3.0-or-later
// A Bait & Tackle match's choice as bytes: what its recording keeps after the
// header's last field, where WA.exe never reads, and what the host of an
// online match sends its players (protocol/lobby, BT_RULES).
#pragma once

#include <wh/sim/setup/bt_choice.hh>

#include <cstdint>
#include <span>
#include <vector>

namespace wh::match_setup {

// The version of B&T's rules this build plays, which the players of an online
// match must share. It goes up with every change that plays a Bait & Tackle
// match differently from the same choice, seed and commands.
inline constexpr std::uint8_t BT_RULES_VERSION = 3;

[[nodiscard]] std::vector<std::uint8_t> bt_rules_bytes(const sim::setup::BtChoice& choice);

// The choice the bytes keep: a WA match for none, as in WA.exe's recordings,
// and for bytes this build doesn't know. A kind the bytes are older than isn't
// in the match.
[[nodiscard]] sim::setup::BtChoice bt_choice_of(std::span<const std::uint8_t> bytes);

}  // namespace wh::match_setup
