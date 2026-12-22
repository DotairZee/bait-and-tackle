// SPDX-License-Identifier: GPL-3.0-or-later
// WA.exe's own blocks of the ones a match keeps with room for a wide match's
// teams (ids::wide_match), and back: the same fields, the six teams' alone. A
// match of six teams or fewer keeps the slots past the sixth clear, so nothing
// is lost on the way, and what is read back has them clear again.
#pragma once

#include <wh/ids/teams.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_data.hh>
#include <wh/sim/state/settings_block.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace wh::sim {

// The first elements of `from` that `to` has room for.
template <typename Element, std::size_t TO, std::size_t FROM>
void copy_first(std::array<Element, TO>& to, const std::array<Element, FROM>& from) {
    std::ranges::copy(std::span(from).first(std::min(TO, FROM)), to.begin());
}

// `size` bytes of `from` at `from_at` into `to` at `to_at`.
template <typename To, typename From>
void copy_bytes(To& to, std::size_t to_at, const From& from, std::size_t from_at, std::size_t size) {
    std::ranges::copy(std::as_bytes(std::span(&from, 1)).subspan(from_at, size),
                      std::as_writable_bytes(std::span(&to, 1)).subspan(to_at, size).begin());
}

template <std::size_t TO, std::size_t FROM>
[[nodiscard]] RandomBlockOf<TO> with_teams(const RandomBlockOf<FROM>& from) {
    RandomBlockOf<TO> to{};
    copy_bytes(to, 0, from, 0, offsetof(RandomBlockOf<TO>, health_bar_shown));
    copy_first(to.health_bar_shown, from.health_bar_shown);
    copy_first(to.health_bar_target, from.health_bar_target);
    to.game_state = from.game_state;
    return to;
}

// WA.exe keeps the sixth team's alliance in the dword after its records; a
// block of more teams has it in the seventh record.
[[nodiscard]] inline WaTeamRegion wa_block(const TeamRegion& from) {
    WaTeamRegion to{};
    to.turn_kills = from.turn_kills;
    copy_first(to.teams, from.teams);
    to.last_team_alliance_group = from.teams.at(ids::WA_TEAMS).previous_alliance_group;
    to.team_count = from.team_count;
    copy_first(to.inventories, from.inventories);
    to.alliance_group_count = from.alliance_group_count;
    to.unknown_1 = from.unknown_1;
    to.worm_awaiting_spawn = from.worm_awaiting_spawn;
    return to;
}

[[nodiscard]] inline TeamRegion match_block(const WaTeamRegion& from) {
    TeamRegion to{};
    to.turn_kills = from.turn_kills;
    copy_first(to.teams, from.teams);
    to.teams.at(ids::WA_TEAMS).previous_alliance_group = from.last_team_alliance_group;
    to.team_count = from.team_count;
    copy_first(to.inventories, from.inventories);
    to.alliance_group_count = from.alliance_group_count;
    to.unknown_1 = from.unknown_1;
    to.worm_awaiting_spawn = from.worm_awaiting_spawn;
    return to;
}

template <std::size_t TO, std::size_t FROM>
[[nodiscard]] ManagerTurnBlockOf<TO> with_teams(const ManagerTurnBlockOf<FROM>& from) {
    ManagerTurnBlockOf<TO> to{};
    copy_bytes(to, 0, from, 0, offsetof(ManagerTurnBlockOf<TO>, cursors));
    const auto cursors = [](TurnCursorsOf<TO>& into, const TurnCursorsOf<FROM>& of) {
        into.alliance = of.alliance;
        copy_first(into.teams, of.teams);
        into.placing_worms = of.placing_worms;
    };
    cursors(to.cursors, from.cursors);
    cursors(to.saved_cursors, from.saved_cursors);
    constexpr std::size_t AFTER = offsetof(ManagerTurnBlockOf<TO>, team);
    copy_bytes(to, AFTER, from, offsetof(ManagerTurnBlockOf<FROM>, team), sizeof(to) - AFTER);
    return to;
}

// Into `to`, as the blocks are too big for a caller's stack twice over.
template <std::size_t TO, std::size_t FROM>
void copy_with_teams(SettingsBlockOf<TO>& to, const SettingsBlockOf<FROM>& from) {
    using To = SettingsBlockOf<TO>;
    using From = SettingsBlockOf<FROM>;
    copy_bytes(to, 0, from, 0, offsetof(To, roster));
    copy_first(to.roster, from.roster);
    copy_first(to.roster_selectors, from.roster_selectors);
    constexpr std::size_t QUEUES = offsetof(To, event_queue_count);
    copy_bytes(to, QUEUES, from, offsetof(From, event_queue_count), offsetof(To, alliances) - QUEUES);
    copy_first(to.alliances, from.alliances);
    constexpr std::size_t REST = offsetof(To, first_alliance);
    copy_bytes(to, REST, from, offsetof(From, first_alliance), sizeof(To) - REST);
}

}  // namespace wh::sim
