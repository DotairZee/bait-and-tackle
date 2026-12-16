// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's replay header (kinds 2 and 3) as a match request and back: the
// request carries the header's state as the settings hold it, each event and
// sequence step as the match keeps its record, and the header written from
// the request is the one read.
#include <wh/match_setup/replay_request.hh>
#include <wh/protocol/wagame.hh>
#include <wh/protocol/wagame_header.hh>
#include <wh/sim/setup/host_switches.hh>
#include <wh/sim/state/mission_script.hh>

#include <support/builtin_schemes_program.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

namespace wagame = wh::protocol::wagame;
using wh::sim::ScriptCode;
using wh::sim::setup::HostSwitches;

namespace {

wagame::MissionSetup mission_setup() {
    wagame::MissionSetup setup;
    setup.winning_condition = std::int8_t{3};
    setup.seed = 77;
    setup.player_names = {{.bytes = {'P', 'i', 'o'}}};
    wagame::MissionState& state = setup.state;
    state.teams[0].unknown_1 = 3;
    state.teams[0].worms[0] = {.initial_health = 62,
                               .vital = 1,
                               .fixed_weapon = 5,
                               .action_radius = 300,
                               .artillery_mode = 1,
                               .poison = 4,
                               .has_spawn = 1,
                               .spawn = wagame::SpawnPoint{.x = 62, .y = 622}};
    state.teams[1].worms[0] = {.initial_health = 100,
                               .vital = 0,
                               .fixed_weapon = 0,
                               .action_radius = 0,
                               .artillery_mode = 0,
                               .poison = 0,
                               .has_spawn = 0,
                               .spawn = std::nullopt};
    state.lead = 1;
    wagame::MissionAlliance alliance{.first_team = 2, .ammo = {}, .delays = {}};
    alliance.ammo[0] = 0xFF;
    alliance.ammo[1] = 0xFF;
    alliance.delays[2] = 3;
    state.alliances = {alliance, wagame::MissionAlliance{}};
    state.events = {
        {.turn = 3,
         .event = {.code = wagame::EventCode::PLACE_TARGET,
                   .payload = wagame::PlaceTarget{.bonus_points = 10,
                                                  .bonus_turn_extension = 2,
                                                  .x = 770,
                                                  .y = -1,
                                                  .target_type = 1,
                                                  .fall_speed = 1,
                                                  .unknown_1 = 0,
                                                  .on_ground = 0,
                                                  .marked = 1,
                                                  .vital = 1}}},
        {.turn = 0,
         .event = {.code = wagame::EventCode::PLACE_WEAPON_CRATE,
                   .payload = wagame::PlaceWeaponCrate{.bonus_points = 1,
                                                       .bonus_turn_extension = 0,
                                                       .x = -5,
                                                       .y = 40,
                                                       .contents = 6,
                                                       .ammo = 0xFFFFFFFF,
                                                       .on_ground = 1,
                                                       .marked = 0,
                                                       .vital = 1}}},
        {.turn = 1,
         .event = {.code = wagame::EventCode::PLACE_HEALTH_CRATE,
                   .payload = wagame::PlaceHealthCrate{.bonus_points = 0,
                                                       .bonus_turn_extension = 4,
                                                       .x = 100,
                                                       .y = 200,
                                                       .health = 15,
                                                       .on_ground = 0,
                                                       .marked = 1,
                                                       .vital = 0}}},
        {.turn = 2,
         .event = {.code = wagame::EventCode::PLACE_MINE,
                   .payload = wagame::PlaceObject{.x = 300, .y = 10, .on_ground = 7}}},
        {.turn = 4, .event = {.code = wagame::EventCode::JUMP_TO_TURN, .payload = wagame::TurnNumber{.turn = 2}}},
        {.turn = 5, .event = {.code = wagame::EventCode::UNKNOWN_19, .payload = wagame::TurnNumber{.turn = 9}}},
        {.turn = 6, .event = {.code = wagame::EventCode::UNKNOWN_9, .payload = std::monostate{}}},
    };
    state.sequence = {
        {.code = wagame::EventCode::SHOW_TEXT, .payload = wagame::ShowText{.text = {.bytes = {'H', 'i'}}}},
        {.code = wagame::EventCode::UNKNOWN_16, .payload = std::monostate{}},
        {.code = wagame::EventCode::WAIT_TURN, .payload = wagame::TurnNumber{.turn = 8}},
        {.code = wagame::EventCode::PLACE_DRUM, .payload = wagame::PlaceObject{.x = 1, .y = 2, .on_ground = 0}},
    };
    state.value_byte = -1;
    state.value_word = 0xFFDD;
    state.percent = 96;
    state.unknown_1 = 5;
    state.unknown_2 = 7;
    state.unknown_3[0] = 9;
    state.unknown_3[0x197] = 8;
    state.unknown_4[1] = 2;
    state.unknown_5[0] = 4;
    state.unknown_5[0x28] = 6;
    return setup;
}

wagame::Header mission_header(wagame::BodyKind kind) {
    wagame::Header header;
    header.prefix.format_version = 20;
    header.prefix.logic_version = 500;
    header.prefix.kind = kind;
    header.prefix.times = {{.time = 20, .kind = wagame::TimestampKind::CREATION}};
    header.setup = mission_setup();
    header.build_stamp = wh::match_setup::BUILD_STAMP_3_8_1;
    wagame::TeamSlot human;
    human.name = wagame::CountedString<16>{.bytes = {'L'}};
    human.worm_names.fill(wagame::CountedString<16>{.bytes = {'W'}});
    // Header format 14 on carries it.
    human.fanfare_built_in = std::uint8_t{1};
    header.teams[0] = human;
    wagame::TeamSlot computer = human;
    computer.player = -50;
    computer.alliance = 1;
    header.teams[1] = computer;
    return header;
}

}  // namespace

TEST_CASE("a mission's header is a request with its state as the settings hold it", "[replay request]") {
    const auto request =
        wh::match_setup::request_from_header(mission_header(wagame::BodyKind::MISSION_CONDITION_1_OR_3), HostSwitches{},
                                             wh::assets::test::made_builtin_schemes());
    REQUIRE(request.has_value());
    // Its computer team too, and no players or alliance order.
    REQUIRE(request->teams[1].has_value());
    CHECK(request->teams[1].value().player == -50);
    CHECK(request->alliances.entries.empty());
    CHECK(request->plays_recording);
    REQUIRE(request->mission.has_value());
    const wh::sim::setup::MissionChoice& mission = request->mission.value();
    CHECK(mission.win_condition == wh::sim::WinCondition::PLAYERS_SURVIVE);
    CHECK(mission.winning_condition == 3);
    CHECK(mission.match_seed == 77);
    CHECK(mission.participant_names == std::vector<std::vector<std::uint8_t>>{{'P', 'i', 'o'}});
    CHECK(mission.team_bytes[0] == 3);
    CHECK(mission.worms[0][0].health == 62);
    CHECK(mission.worms[0][0].action_radius == 300);
    CHECK(mission.worms[0][0].start_x == 62);
    CHECK(mission.worms[0][0].start_y == 622);
    CHECK(mission.worms[1][0].has_start == 0);
    CHECK(mission.worms[1][0].start_x == 0);
    CHECK(mission.first_alliance == 1);
    REQUIRE(mission.alliances.size() == 2);
    CHECK(mission.alliances[0].opening_team == 2);
    CHECK(mission.alliances[0].ammo[0] == -1);
    CHECK(mission.alliances[0].delays[1] == 3);
    CHECK(mission.fixed_wind);
    CHECK(mission.max_wind == -35);
    CHECK(mission.friction_percent == 96);
    CHECK(mission.start_wait_seconds == 5);
    CHECK(mission.lag_wait_seconds == 7);
    CHECK(mission.weapon_parameters[0x197] == 8);
    // The rules: 11 bytes, the build byte, which 3.8.1 doesn't write, then 0x29.
    CHECK(mission.rules[1] == 2);
    CHECK(mission.rules[11] == 0);
    CHECK(mission.rules[12] == 4);
    CHECK(mission.rules[12 + 0x28] == 6);

    // The records as the match keeps them.
    REQUIRE(mission.events.size() == 7);
    CHECK(mission.events[0].turn == 3);
    CHECK(mission.events[0].code == ScriptCode::PLACE_TARGET);
    const auto target = wh::sim::script_payload<wh::sim::ScriptTarget>(mission.events[0].payload);
    CHECK(target.bonus_points == 10);
    CHECK(target.x == 770);
    CHECK(target.y == -1);
    CHECK(target.target_type == 1);
    CHECK(target.fall_speed == 1);
    CHECK(target.marked == 1);
    CHECK(target.vital == 1);
    const auto weapon = wh::sim::script_payload<wh::sim::ScriptWeaponCrate>(mission.events[1].payload);
    CHECK(weapon.x == -5);
    CHECK(weapon.weapon == wh::ids::Weapon::GRENADE);
    CHECK(weapon.ammo == -1);
    CHECK(weapon.on_ground == 1);
    CHECK(weapon.vital == 1);
    const auto health = wh::sim::script_payload<wh::sim::ScriptHealthCrate>(mission.events[2].payload);
    CHECK(health.bonus_turn_extension == 4);
    CHECK(health.health == 15);
    CHECK(health.marked == 1);
    const auto mine = wh::sim::script_payload<wh::sim::ScriptObject>(mission.events[3].payload);
    CHECK(mine.x == 300);
    CHECK(mine.on_ground == 7);
    CHECK(wh::sim::script_payload<wh::sim::ScriptTurn>(mission.events[4].payload).turn == 2);
    CHECK(wh::sim::script_payload<wh::sim::ScriptTurn>(mission.events[5].payload).turn == 9);
    CHECK(mission.events[6].payload == wh::sim::ScriptPayload{});
    REQUIRE(mission.steps.size() == 4);
    CHECK(mission.steps[0].code == ScriptCode::SHOW_TEXT);
    CHECK(mission.steps[0].payload[0] == 'H');
    CHECK(mission.steps[0].payload[2] == 0);
    CHECK(mission.steps[1].code == ScriptCode::WAIT_FOR_TARGETS);
    CHECK(wh::sim::script_payload<wh::sim::ScriptTurn>(mission.steps[2].payload).turn == 8);
}

TEST_CASE("a mission's request writes the header it was read from", "[replay request]") {
    for (const wagame::BodyKind kind : {wagame::BodyKind::MISSION, wagame::BodyKind::MISSION_CONDITION_1_OR_3}) {
        const wagame::Header header = mission_header(kind);
        const auto request =
            wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
        REQUIRE(request.has_value());
        const wagame::Header written = wh::match_setup::header_from_request(*request, 20);
        CHECK(written.prefix.kind == kind);
        CHECK(written.setup == header.setup);
        CHECK(written.teams == header.teams);
        const auto bytes = wagame::write_header(written);
        REQUIRE(bytes.has_value());
        CHECK(wagame::parse_header(*bytes, wagame::NEWEST_FORMAT) == written);
    }
}

TEST_CASE("a mission's free wind is its byte, and a build byte goes in the rules", "[replay request]") {
    wagame::Header header = mission_header(wagame::BodyKind::MISSION);
    auto& setup = std::get<wagame::MissionSetup>(header.setup);
    setup.state.value_byte = 40;
    setup.state.value_word = 0;
    setup.state.build_byte = std::uint8_t{5};
    setup.winning_condition.reset();
    const auto request =
        wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
    REQUIRE(request.has_value());
    CHECK(request->mission.value().win_condition == wh::sim::WinCondition::PLAYERS_VS_COMPUTER);
    CHECK(request->mission.value().winning_condition == -1);
    CHECK_FALSE(request->mission.value().fixed_wind);
    CHECK(request->mission.value().max_wind == 40);
    CHECK(request->mission.value().rules[11] == 5);

    // Written again as 3.8.1 writes it: no build byte.
    const wagame::Header written = wh::match_setup::header_from_request(*request, 20);
    const auto& again = std::get<wagame::MissionSetup>(written.setup);
    CHECK(again.state.value_byte == 40);
    CHECK(again.state.value_word == 0);
    CHECK_FALSE(again.state.build_byte.has_value());
}
