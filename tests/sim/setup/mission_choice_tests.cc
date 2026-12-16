// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's choice (setup/mission_choice.hh): prepare_settings writes it
// into the settings in place of the scheme's expansion, the alliance draw,
// the weapon rows and the seed roll, and mission_of reads the same choice
// back from them, kept to the settings' own room.
#include <wh/sim/setup/mission_choice.hh>
#include <wh/sim/setup/prepare_settings.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

using namespace wh::sim;
using namespace wh::sim::setup;

namespace {

// Two teams, in alliances 0 and 1.
MatchRequest two_teams() {
    MatchRequest request;
    request.logic_version = 500;
    request.rolling_seed = 1;

    for (std::int8_t slot = 0; slot < 2; ++slot) {
        TeamChoice team;
        team.name = std::vector<std::uint8_t>{static_cast<std::uint8_t>('a' + slot)};
        team.alliance = slot;
        team.worm_count = 1;
        request.teams[static_cast<std::size_t>(slot)] = team;
    }

    return request;
}

MissionChoice made_choice() {
    MissionChoice mission;
    mission.win_condition = WinCondition::PLAYERS_SURVIVE;
    mission.winning_condition = 3;
    mission.match_seed = 77;
    mission.participant_names = {{'P', 'i', 'o'}};
    mission.team_bytes[1] = 4;
    mission.worms[0][0] = {.health = 62,
                           .must_survive = 1,
                           .fixed_weapon = 0,
                           .action_radius = 0,
                           .artillery = 0,
                           .poison = 0,
                           .has_start = 1,
                           .start_x = 62,
                           .start_y = 622};
    mission.worms[1][0] = {.health = 80,
                           .must_survive = 0,
                           .fixed_weapon = 5,
                           .action_radius = 300,
                           .artillery = 1,
                           .poison = 3,
                           .has_start = 0,
                           .start_x = 0,
                           .start_y = 0};
    mission.first_alliance = 1;
    AllianceRow row;
    row.opening_team = 2;
    row.ammo[1] = -1;
    row.delays[2] = 3;
    mission.alliances = {row, AllianceRow{}};
    MissionEvent event{.turn = 3, .code = ScriptCode::PLACE_TARGET, .payload = {}};
    event.payload[0] = 9;
    mission.events = {event};
    MissionStep step{.code = ScriptCode::SHOW_TEXT, .payload = {}};
    step.payload[0] = 'H';
    mission.steps = {step, MissionStep{}};
    mission.fixed_wind = true;
    mission.max_wind = -35;
    mission.friction_percent = 96;
    mission.start_wait_seconds = 5;
    mission.lag_wait_seconds = 7;
    mission.weapon_parameters[0] = 8;
    mission.rules[1] = 2;
    return mission;
}

}  // namespace

TEST_CASE("a mission's choice sets the settings, and they give the same choice back", "[setup][mission]") {
    MatchRequest request = two_teams();
    request.mission = made_choice();
    const auto prepared = prepare_settings(request);
    REQUIRE(prepared.has_value());
    const SettingsBlock& settings = prepared->settings;
    CHECK(settings.win_condition == WinCondition::PLAYERS_SURVIVE);
    // The seed is the mission's, not rolled.
    CHECK(settings.match_seed == 77);
    CHECK(settings.participant_count == 1);
    CHECK(settings.roster[0].worms[0].health == 62);
    CHECK(settings.roster[1].unused_1 == 4);
    CHECK(settings.alliances[0].opening_team == 2);
    CHECK(settings.event_queue_count == 1);
    CHECK(settings.setup_queue_count == 2);
    CHECK(settings.fixed_wind == 1);
    CHECK(settings.friction_from_percent == 1);
    CHECK(mission_of(settings) == request.mission.value());

    // Without a fixed wind.
    MatchRequest free = two_teams();
    free.mission = made_choice();
    free.mission.value().fixed_wind = false;
    const auto freed = prepare_settings(free);
    REQUIRE(freed.has_value());
    CHECK(freed->settings.fixed_wind == 0);
    CHECK_FALSE(mission_of(freed->settings).fixed_wind);
}

TEST_CASE("a mission's choice keeps to the settings' room, and so does the choice read from them", "[setup][mission]") {
    MatchRequest request = two_teams();
    MissionChoice crowded = made_choice();
    // 14 participants with names past 16 bytes, three alliances for two and
    // 129 entries in each queue.
    crowded.participant_names.assign(14, std::vector<std::uint8_t>(20, 'n'));
    crowded.alliances.resize(3);
    const MissionEvent event = crowded.events.at(0);
    const MissionStep step = crowded.steps.at(0);
    crowded.events.assign(129, event);
    crowded.steps.assign(129, step);
    request.mission = crowded;
    const auto prepared = prepare_settings(request);
    REQUIRE(prepared.has_value());
    const SettingsBlock& settings = prepared->settings;
    CHECK(settings.participant_count == 13);
    CHECK(settings.participants[12].name[15] == 'n');
    CHECK(settings.participants[12].name[16] == 0);
    CHECK(settings.event_queue_count == MISSION_QUEUE_LENGTH);
    CHECK(settings.setup_queue_count == MISSION_QUEUE_LENGTH);

    const MissionChoice read = mission_of(settings);
    CHECK(read.participant_names.size() == 13);
    CHECK(read.participant_names[0].size() == 16);
    CHECK(read.alliances.size() == 2);
    CHECK(read.events.size() == MISSION_QUEUE_LENGTH);
    CHECK(read.steps.size() == MISSION_QUEUE_LENGTH);

    // Counts past the room in the settings read as the room.
    auto copy = std::make_unique<SettingsBlock>(settings);
    copy->participant_count = 20;
    copy->alliance_count = 9;
    copy->event_queue_count = 200;
    copy->setup_queue_count = 200;
    const MissionChoice past = mission_of(*copy);
    CHECK(past.participant_names.size() == 13);
    CHECK(past.alliances.size() == copy->alliances.size());
    CHECK(past.events.size() == MISSION_QUEUE_LENGTH);
    CHECK(past.steps.size() == MISSION_QUEUE_LENGTH);
}
