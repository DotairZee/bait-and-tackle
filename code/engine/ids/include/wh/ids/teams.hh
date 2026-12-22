// SPDX-License-Identifier: GPL-3.0-or-later
// How many teams a match holds, and how many worms a team. WA.exe's tables
// hold six teams, and so do its files and its messages. A Bait & Tackle match
// may hold up to ten: past six it is a wide match, whose state, recording and
// request carry the added teams as well, and which WA.exe can't play. A match
// of six teams or fewer is WA's to the byte.
#pragma once

#include <cstddef>
#include <cstdint>

namespace wh::ids {

inline constexpr std::size_t WA_TEAMS = 6;
inline constexpr std::size_t MOST_TEAMS = 10;
inline constexpr std::size_t TEAM_WORMS = 8;
inline constexpr std::size_t MOST_WORMS = MOST_TEAMS * TEAM_WORMS;

// Teams are in alliances by their colours, a colour each at most.
inline constexpr std::size_t WA_TEAM_COLOURS = WA_TEAMS;
inline constexpr std::size_t TEAM_COLOURS = MOST_TEAMS;

// Whether a match of `teams` teams is a wide match.
[[nodiscard]] constexpr bool wide_match(std::size_t teams) { return teams > WA_TEAMS; }

// The team slots a match of `teams` teams goes through: WA's six, which it
// goes through whatever the match's teams, or in a wide match every one.
[[nodiscard]] constexpr std::size_t team_slots(std::size_t teams) { return wide_match(teams) ? MOST_TEAMS : WA_TEAMS; }

// Whether `team`, counted from 1, is one of the slots of a match of `teams`.
[[nodiscard]] constexpr bool team_slot(std::int64_t team, std::size_t teams) {
    return team >= 1 && team <= static_cast<std::int64_t>(team_slots(teams));
}

// Many of WA.exe's tables by team colour have ten entries, the six teams' and
// four others' (grey, black, white): an added colour has its entry after them.
inline constexpr std::size_t WA_COLOUR_ENTRIES = 10;
inline constexpr std::size_t ADDED_TEAM_COLOURS = TEAM_COLOURS - WA_TEAM_COLOURS;

[[nodiscard]] constexpr bool added_colour(std::int64_t colour) {
    return colour >= static_cast<std::int64_t>(WA_TEAM_COLOURS) && colour < static_cast<std::int64_t>(TEAM_COLOURS);
}

// The entry of a team's colour in such a table; one past the colours is its own.
[[nodiscard]] constexpr std::int32_t colour_entry(std::int32_t colour) {
    constexpr auto PAST = static_cast<std::int32_t>(WA_COLOUR_ENTRIES - WA_TEAM_COLOURS);
    return added_colour(colour) ? colour + PAST : colour;
}

}  // namespace wh::ids
