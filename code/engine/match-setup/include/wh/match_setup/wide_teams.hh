// SPDX-License-Identifier: GPL-3.0-or-later
// The teams of a Bait & Tackle match that WA.exe's recording header can't
// hold: those past its six slots, and the colours past its six. The header
// keeps the first six slots, each in a colour WA.exe reads and with no order
// of alliances, and after its last field, where WA.exe never reads, come the
// teams' own colours, the order and the teams past the sixth. A match that
// fits WA's header has none of this.
#pragma once

#include <wh/ids/teams.hh>
#include <wh/protocol/wagame_header.hh>
#include <wh/sim/setup/alliance_choice.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace wh::match_setup {

using TeamSlots = std::array<std::optional<protocol::wagame::TeamSlot>, ids::MOST_TEAMS>;

struct WideTeams {
    // Every team of the match, in its own colour.
    TeamSlots teams;
    sim::setup::AllianceChoice alliances;

    friend bool operator==(const WideTeams&, const WideTeams&) = default;
};

// Whether the teams are ones WA.exe's header can't hold.
[[nodiscard]] bool past_wa_header(const TeamSlots& teams);

// Puts the teams into `header`: its own six slots, and what they can't hold
// after what `header` keeps past its last field. Its order of alliances goes
// there with them.
void put_wide_teams(protocol::wagame::Header& header, const WideTeams& wide);

// What a header's last bytes are.
enum class WideTeamsRead : std::uint8_t {
    NONE,     // WA's six slots are the whole match
    HELD,     // the wide teams follow
    DAMAGED,  // they follow, but don't read
};

struct TrailingParts {
    WideTeamsRead read = WideTeamsRead::NONE;
    WideTeams wide;                     // for HELD
    std::span<const std::uint8_t> own;  // the bytes before them, all for NONE
};

[[nodiscard]] TrailingParts trailing_parts(const protocol::wagame::Header& header);

// Every team a header's match has: its own slots, or the wide teams.
[[nodiscard]] TeamSlots teams_of(const protocol::wagame::Header& header);

}  // namespace wh::match_setup
