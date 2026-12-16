// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's state in a replay's header (kinds 2 and 3) and the settings it
// stands for, both ways: WA.exe's reader stores each field straight into the
// settings, an event or a sequence step into its 0x88- or 0x84-byte record
// (docs/formats/assets/missions.md, section 5.5).
#pragma once

#include <wh/protocol/wagame_header.hh>
#include <wh/sim/setup/mission_choice.hh>

#include <cstdint>

namespace wh::match_setup {

// The header's state as the settings hold it. `kind` is the header's body
// kind (2 or 3), the match's win condition.
[[nodiscard]] sim::setup::MissionChoice mission_choice(const protocol::wagame::MissionSetup& setup,
                                                       protocol::wagame::BodyKind kind);

// What WA.exe writes for the settings: format 20, build 3.8.1, so a worm's
// spawn point only where it has one and no build byte.
[[nodiscard]] protocol::wagame::MissionSetup mission_setup(const sim::setup::MissionChoice& mission);

// The body kind a mission's win condition is written as.
[[nodiscard]] protocol::wagame::BodyKind mission_kind(const sim::setup::MissionChoice& mission);

}  // namespace wh::match_setup
