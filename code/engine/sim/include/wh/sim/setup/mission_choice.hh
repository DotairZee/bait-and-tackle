// SPDX-License-Identifier: GPL-3.0-or-later
// What a mission or a training lesson sets before its match: the parts of the
// settings block that a mission's replay header carries (header kinds 2 and
// 3). WA.exe reads them straight into the settings in place of the scheme's
// expansion, the alliance draw, the weapon rows and the seed roll that a
// kind 1 header's match runs; then the logic version's compatibility
// overrides run over them, with the extended options at their defaults.
//
// The same choice sets up a mission played here, so a match and its
// recording set up alike: mission_of takes it from the settings a mission's
// own setup left.
#pragma once
#include <wh/ids/teams.hh>
#include <wh/sim/state/alliance_row.hh>
#include <wh/sim/state/mission_script.hh>
#include <wh/sim/state/settings.hh>
#include <wh/sim/state/settings_block.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::sim::setup {

struct PreMatch;

// What a mission sets of one roster worm; its name stays the team's.
struct MissionWormChoice {
    std::uint16_t health = 0;
    std::uint8_t must_survive = 0;
    // A computer worm's: its one weapon (a weapon kind, at most 70) and how
    // far it may go.
    std::uint8_t fixed_weapon = 0;
    std::uint16_t action_radius = 0;
    std::uint8_t artillery = 0;
    std::uint16_t poison = 0;
    std::uint8_t has_start = 0;
    std::int32_t start_x = 0;
    std::int32_t start_y = 0;

    friend bool operator==(const MissionWormChoice&, const MissionWormChoice&) = default;
};

// Settings 0xD924 to 0xD958, worm_placement to score_spending_blocked, as
// the header holds them; byte 0xD92F is the header's build byte.
inline constexpr std::size_t MISSION_RULES_OFFSET = offsetof(SettingsBlock, worm_placement);
inline constexpr std::size_t MISSION_RULES_SIZE =
    offsetof(SettingsBlock, undefined_weapons_cleared) - MISSION_RULES_OFFSET;

struct MissionChoice {
    // The header's kind: players against the computer (2) or the players
    // surviving (3).
    WinCondition win_condition = WinCondition::PLAYERS_VS_COMPUTER;
    // The mission file's WinningCondition, -1 before header format 13. Only
    // the front end reads it.
    std::int8_t winning_condition = -1;
    std::uint32_t match_seed = 0;
    // The participants' names (at most 13, 16 bytes each), which set the
    // participant count; nothing else of a participant is set.
    std::vector<std::vector<std::uint8_t>> participant_names;
    // Per roster record, its byte 4 and its eight worms.
    std::array<std::uint8_t, ids::WA_TEAMS> team_bytes{};
    std::array<std::array<MissionWormChoice, ids::TEAM_WORMS>, ids::WA_TEAMS> worms{};
    std::int8_t first_alliance = 0;
    // One per alliance in use: the opening team, the ammunition and the
    // delays.
    std::vector<AllianceRow> alliances;
    std::vector<MissionEvent> events;  // at most 128
    std::vector<MissionStep> steps;    // at most 128
    bool fixed_wind = false;
    std::int16_t max_wind = 0;
    std::uint8_t friction_percent = 0;
    std::uint16_t start_wait_seconds = 0;
    std::uint16_t lag_wait_seconds = 0;
    std::array<std::uint8_t, 0x198> weapon_parameters{};
    std::array<std::uint8_t, MISSION_RULES_SIZE> rules{};

    friend bool operator==(const MissionChoice&, const MissionChoice&) = default;
};

// The choice into the settings, after the team build: what WA.exe's reader
// of a mission's state stores. It ends with the compatibility overrides.
void apply_mission(const MissionChoice& mission, PreMatch& match);

// The choice the settings hold, as a recording of the match writes it.
[[nodiscard]] MissionChoice mission_of(const SettingsBlock& settings);

}  // namespace wh::sim::setup
