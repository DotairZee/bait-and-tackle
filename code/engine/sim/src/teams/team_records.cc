// SPDX-License-Identifier: GPL-3.0-or-later
#include <teams/team_records.hh>

#include <state/wa_teams.hh>

#include <wh/ids/teams.hh>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

namespace wh::sim {

namespace {

// Where the bags (RandomBlock) and the team region start, counted from the
// bags' start: the team region follows the bags directly.
constexpr std::int64_t BAGS_AT = 0;

template <std::size_t TEAMS>
constexpr std::int64_t TEAMS_AT = BAGS_AT + std::int64_t{sizeof(RandomBlockOf<TEAMS>)};

// The dword `at` bytes from the bags' start, if `bytes` (from `from` on)
// hold it.
std::optional<std::uint32_t> word_in(std::span<const std::byte> bytes, std::int64_t from, std::int64_t at) {
    const std::int64_t offset = at - from;
    if (offset < 0 || offset + std::int64_t{sizeof(std::uint32_t)} > std::ssize(bytes)) {
        return std::nullopt;
    }

    std::uint32_t word = 0;
    std::memcpy(&word, bytes.subspan(static_cast<std::size_t>(offset)).data(), sizeof word);
    return word;
}

// The dword of a worm's record in blocks of `TEAMS` teams, whatever the
// numbers of the team and the worm: what the bags and the region hold there.
template <std::size_t TEAMS>
std::optional<std::uint32_t> word_of(const RandomBlockOf<TEAMS>& bags, const TeamRegionOf<TEAMS>& region,
                                     std::uint32_t team, std::int32_t worm, std::size_t field) {
    constexpr std::int64_t REGION_AT = TEAMS_AT<TEAMS>;
    const std::int64_t at =
        REGION_AT + std::int64_t{offsetof(TeamRegionOf<TEAMS>, teams)} +
        std::int64_t{sizeof(TeamRecord)} * (std::int64_t{team} - 1) + std::int64_t{offsetof(TeamRecord, worms)} +
        std::int64_t{sizeof(WormRecord)} * (std::int64_t{worm} - 1) + static_cast<std::int64_t>(field);
    return at >= REGION_AT ? word_in(std::as_bytes(std::span(&region, 1)), REGION_AT, at)
                           : word_in(std::as_bytes(std::span(&bags, 1)), BAGS_AT, at);
}

}  // namespace

const AllianceInventory& inventory_of(const MatchState& match, std::uint32_t team) {
    const auto alliance = static_cast<std::size_t>(alliance_of(match, team));
    assert(alliance < match.data.teams.inventories.size());
    return match.data.teams.inventories[alliance];
}

AllianceInventory& inventory_of(MatchState& match, std::uint32_t team) {
    const auto alliance = static_cast<std::size_t>(alliance_of(match, team));
    assert(alliance < match.data.teams.inventories.size());
    return match.data.teams.inventories[alliance];
}

namespace {

// Whether `weapon` is kept in the B&T block.
// A Bait & Tackle kind's count and delay are in Bait & Tackle's block,
// which stays empty in a WA match.
bool kept_by_bt(Weapon weapon) { return ids::bt_weapon(weapon); }

}  // namespace

std::int32_t& ammo_count(MatchState& match, std::size_t alliance, Weapon weapon) {
    if (kept_by_bt(weapon)) {
        return match.bt.inventories.at(alliance).counts[ids::bt_weapon_index(weapon)];
    }

    return match.data.teams.inventories.at(alliance).counts.at(weapon_index(weapon));
}

std::int32_t ammo_count(const MatchState& match, std::size_t alliance, Weapon weapon) {
    if (kept_by_bt(weapon)) {
        return match.bt.inventories.at(alliance).counts[ids::bt_weapon_index(weapon)];
    }

    return match.data.teams.inventories.at(alliance).counts.at(weapon_index(weapon));
}

std::int32_t& weapon_delay(MatchState& match, std::size_t alliance, Weapon weapon) {
    if (kept_by_bt(weapon)) {
        return match.bt.inventories.at(alliance).delays[ids::bt_weapon_index(weapon)];
    }

    return match.data.teams.inventories.at(alliance).flags.at(weapon_index(weapon));
}

std::int32_t weapon_delay(const MatchState& match, std::size_t alliance, Weapon weapon) {
    if (kept_by_bt(weapon)) {
        return match.bt.inventories.at(alliance).delays[ids::bt_weapon_index(weapon)];
    }

    return match.data.teams.inventories.at(alliance).flags.at(weapon_index(weapon));
}

TeamRecord& team_record(MatchState& match, std::uint32_t team) {
    assert(team >= 1 && team <= match.data.teams.teams.size());
    return match.data.teams.teams[team - 1];
}

WormRecord& worm_record(MatchState& match, std::uint32_t team, std::uint32_t worm) {
    assert(worm >= 1 && worm <= 8);
    return team_record(match, team).worms[worm - 1];
}

const WormRecord& worm_record(const MatchState& match, std::uint32_t team, std::uint32_t worm) {
    assert(team >= 1 && team <= match.data.teams.teams.size());
    assert(worm >= 1 && worm <= 8);
    return match.data.teams.teams[team - 1].worms[worm - 1];
}

std::uint32_t worm_record_word(MatchState& match, std::uint32_t team, std::int32_t worm, std::size_t field) {
    // A match of WA's teams reads WA.exe's blocks where the numbers are past a
    // team's worms, or past its teams; a worm's own record is the same in both.
    const bool own_record =
        ids::team_slot(team, match.settings.team_count) && worm >= 1 && std::cmp_less_equal(worm, ids::TEAM_WORMS);
    const auto word =
        own_record || ids::wide_match(match.settings.team_count)
            ? word_of(match.data.random, match.data.teams, team, worm, field)
            : word_of(with_teams<ids::WA_TEAMS>(match.data.random), wa_block(match.data.teams), team, worm, field);
    if (!word) {
        match.unported.note("a worm record read outside the bags and the team records");
        return 0;
    }

    return *word;
}

std::int32_t alliance_of(const MatchState& match, std::uint32_t team) {
    const TeamRegion& teams = match.data.teams;
    assert(team >= 1 && team <= teams.teams.size());
    return team < teams.teams.size() ? teams.teams[team].previous_alliance_group : teams.last_team_alliance_group;
}

bool has_two_living_worms(const MatchState& match, std::uint32_t team) {
    const TeamRecord& record = match.data.teams.teams[team - 1];
    const auto worms = std::span(record.worms)
                           .first(static_cast<std::size_t>(
                               std::clamp(record.worm_count, 0, static_cast<std::int32_t>(record.worms.size()))));
    return std::ranges::count_if(worms, [](const WormRecord& worm) { return worm.health > 0; }) > 1;
}

std::int32_t available_ammo(const MatchState& match, std::uint32_t team, Weapon weapon) {
    const auto alliance = static_cast<std::size_t>(alliance_of(match, team));
    const Rules rules{match.setup.weapon_rules_version};
    if (weapon_delay(match, alliance, weapon) != 0) {
        if (match.data.teams.worm_awaiting_spawn == 0) {
            return 0;
        }

        // The Teleport still places a worm that waits to be placed.
        if (rules.delays_hold_while_placing() && weapon != Weapon::TELEPORT) {
            return 0;
        }
    }

    // Selecting a worm needs a second one.
    if (rules.select_worm_needs_two() && weapon == Weapon::SELECT_WORM && !has_two_living_worms(match, team)) {
        return 0;
    }

    return ammo_count(match, alliance, weapon);
}

void set_active_worm(MatchState& match, std::uint32_t team, std::uint32_t worm) {
    TeamRecord& record = team_record(match, team);
    ActiveTeams& active = match.transient.active_teams;
    const std::int32_t player = record.player;

    if (worm != 0) {
        if (record.active_worm == 0) {
            ++active.count;
            active.last_team = static_cast<std::int32_t>(team);
            active.last_player = player;

            if (player >= 0) {
                ++active.with_player;

                if (player == match.setup.local_player) {
                    ++active.local;
                } else {
                    ++active.remote;
                }
            }
        }
    } else if (record.active_worm != 0) {
        --active.count;

        if (player >= 0) {
            --active.with_player;

            if (player == match.setup.local_player) {
                --active.local;
            } else {
                --active.remote;
            }
        }
    }

    record.active_worm = worm;
}

}  // namespace wh::sim
