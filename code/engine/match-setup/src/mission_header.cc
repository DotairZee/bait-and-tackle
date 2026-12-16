// SPDX-License-Identifier: GPL-3.0-or-later
#include <mission_header.hh>

#include <wh/ids/weapon.hh>
#include <wh/sim/state/mission_script.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

namespace wh::match_setup {

namespace wagame = protocol::wagame;

namespace {

using sim::ScriptPayload;

// The header's rules: settings 0xD924 to 0xD92E, the build byte, then
// 0xD930 to 0xD958.
constexpr std::size_t RULES_BEFORE_BUILD = 11;
constexpr std::size_t BUILD_BYTE = RULES_BEFORE_BUILD;
constexpr std::size_t RULES_AFTER_BUILD = BUILD_BYTE + 1;

// A record's payload written a field at a time, as WA.exe's reader stores
// them into the cleared record.
class PayloadWriter {
public:
    void u8(std::size_t at, std::uint8_t value) { payload_.at(at) = value; }

    void u16(std::size_t at, std::uint16_t value) {
        u8(at, static_cast<std::uint8_t>(value));
        u8(at + 1, static_cast<std::uint8_t>(value >> 8));
    }

    void u32(std::size_t at, std::uint32_t value) {
        u16(at, static_cast<std::uint16_t>(value));
        u16(at + 2, static_cast<std::uint16_t>(value >> 16));
    }

    [[nodiscard]] const ScriptPayload& payload() const { return payload_; }

private:
    ScriptPayload payload_{};
};

// The offsets in a record's payload, by code (sim/state/mission_script.hh's
// layouts).
constexpr std::size_t BONUS_POINTS = 0x00;
constexpr std::size_t BONUS_TURNS = 0x04;
constexpr std::size_t CRATE_X = 0x08;
constexpr std::size_t CRATE_Y = 0x0A;
constexpr std::size_t CRATE_KIND = 0x0C;  // a weapon crate's weapon, a health crate's health, a target's type
constexpr std::size_t OBJECT_Y = 0x02;
constexpr std::size_t OBJECT_ON_GROUND = 0x04;

ScriptPayload record_payload(const wagame::EventPayload& payload) {
    PayloadWriter out;
    const auto crate = [&](std::uint32_t points, std::uint32_t turns, std::int16_t x, std::int16_t y) {
        out.u32(BONUS_POINTS, points);
        out.u32(BONUS_TURNS, turns);
        out.u16(CRATE_X, static_cast<std::uint16_t>(x));
        out.u16(CRATE_Y, static_cast<std::uint16_t>(y));
    };

    if (const auto* object = std::get_if<wagame::PlaceObject>(&payload)) {
        out.u16(0, static_cast<std::uint16_t>(object->x));
        out.u16(OBJECT_Y, static_cast<std::uint16_t>(object->y));
        out.u8(OBJECT_ON_GROUND, object->on_ground);
    } else if (const auto* weapon = std::get_if<wagame::PlaceWeaponCrate>(&payload)) {
        crate(weapon->bonus_points, weapon->bonus_turn_extension, weapon->x, weapon->y);
        out.u8(CRATE_KIND, weapon->contents);
        out.u32(offsetof(sim::ScriptWeaponCrate, ammo), weapon->ammo);
        out.u8(offsetof(sim::ScriptWeaponCrate, on_ground), weapon->on_ground);
        out.u8(offsetof(sim::ScriptWeaponCrate, marked), weapon->marked);
        out.u8(offsetof(sim::ScriptWeaponCrate, vital), weapon->vital);
    } else if (const auto* health = std::get_if<wagame::PlaceHealthCrate>(&payload)) {
        crate(health->bonus_points, health->bonus_turn_extension, health->x, health->y);
        out.u32(CRATE_KIND, health->health);
        out.u8(offsetof(sim::ScriptHealthCrate, on_ground), health->on_ground);
        out.u8(offsetof(sim::ScriptHealthCrate, marked), health->marked);
        out.u8(offsetof(sim::ScriptHealthCrate, vital), health->vital);
    } else if (const auto* target = std::get_if<wagame::PlaceTarget>(&payload)) {
        crate(target->bonus_points, target->bonus_turn_extension, target->x, target->y);
        out.u8(CRATE_KIND, target->target_type);
        out.u32(offsetof(sim::ScriptTarget, fall_speed), target->fall_speed);
        out.u32(offsetof(sim::ScriptTarget, fuse_seconds), target->unknown_1);
        out.u8(offsetof(sim::ScriptTarget, on_ground), target->on_ground);
        out.u8(offsetof(sim::ScriptTarget, marked), target->marked);
        out.u8(offsetof(sim::ScriptTarget, vital), target->vital);
    } else if (const auto* text = std::get_if<wagame::ShowText>(&payload)) {
        const std::size_t length = std::min(text->text.bytes.size(), sim::SCRIPT_PAYLOAD_SIZE - 1);
        for (std::size_t index = 0; index < length; ++index) {
            out.u8(index, text->text.bytes[index]);
        }
    } else if (const auto* turn = std::get_if<wagame::TurnNumber>(&payload)) {
        out.u32(0, turn->turn);
    }

    return out.payload();
}

std::uint8_t byte_of(std::int32_t value) { return static_cast<std::uint8_t>(value); }

wagame::EventPayload header_payload(sim::ScriptCode code, const ScriptPayload& payload) {
    using enum sim::ScriptCode;
    switch (code) {
    case PLACE_MINE:
    case PLACE_DRUM: {
        const auto object = sim::script_payload<sim::ScriptObject>(payload);
        return wagame::PlaceObject{.x = object.x, .y = object.y, .on_ground = byte_of(object.on_ground)};
    }
    case PLACE_WEAPON_CRATE: {
        const auto crate = sim::script_payload<sim::ScriptWeaponCrate>(payload);
        return wagame::PlaceWeaponCrate{.bonus_points = static_cast<std::uint32_t>(crate.bonus_points),
                                        .bonus_turn_extension = static_cast<std::uint32_t>(crate.bonus_turn_extension),
                                        .x = crate.x,
                                        .y = crate.y,
                                        .contents = byte_of(std::to_underlying(crate.weapon)),
                                        .ammo = static_cast<std::uint32_t>(crate.ammo),
                                        .on_ground = byte_of(crate.on_ground),
                                        .marked = byte_of(crate.marked),
                                        .vital = byte_of(crate.vital)};
    }
    case PLACE_HEALTH_CRATE: {
        const auto crate = sim::script_payload<sim::ScriptHealthCrate>(payload);
        return wagame::PlaceHealthCrate{.bonus_points = static_cast<std::uint32_t>(crate.bonus_points),
                                        .bonus_turn_extension = static_cast<std::uint32_t>(crate.bonus_turn_extension),
                                        .x = crate.x,
                                        .y = crate.y,
                                        .health = static_cast<std::uint32_t>(crate.health),
                                        .on_ground = byte_of(crate.on_ground),
                                        .marked = byte_of(crate.marked),
                                        .vital = byte_of(crate.vital)};
    }
    case PLACE_TARGET: {
        const auto target = sim::script_payload<sim::ScriptTarget>(payload);
        return wagame::PlaceTarget{.bonus_points = static_cast<std::uint32_t>(target.bonus_points),
                                   .bonus_turn_extension = static_cast<std::uint32_t>(target.bonus_turn_extension),
                                   .x = target.x,
                                   .y = target.y,
                                   .target_type = byte_of(target.target_type),
                                   .fall_speed = static_cast<std::uint32_t>(target.fall_speed),
                                   .unknown_1 = static_cast<std::uint32_t>(target.fuse_seconds),
                                   .on_ground = byte_of(target.on_ground),
                                   .marked = byte_of(target.marked),
                                   .vital = byte_of(target.vital)};
    }
    case SHOW_TEXT: {
        wagame::ShowText text;
        const auto end = std::ranges::find(payload.begin(), payload.end() - 1, std::uint8_t{0});
        text.text.bytes.assign(payload.begin(), end);
        return text;
    }
    case JUMP_TO_TURN:
    case WAIT_FOR_TURN:
        return wagame::TurnNumber{.turn =
                                      static_cast<std::uint32_t>(sim::script_payload<sim::ScriptTurn>(payload).turn)};
    default:
        // The other codes have no payload but 19's turn, which no mission
        // file gives.
        if (std::to_underlying(code) == std::to_underlying(wagame::EventCode::UNKNOWN_19)) {
            return wagame::TurnNumber{
                .turn = static_cast<std::uint32_t>(sim::script_payload<sim::ScriptTurn>(payload).turn)};
        }

        return std::monostate{};
    }
}

sim::ScriptCode code_of(wagame::EventCode code) { return static_cast<sim::ScriptCode>(std::to_underlying(code)); }

wagame::MissionEvent header_event(sim::ScriptCode code, const ScriptPayload& payload) {
    return {.code = static_cast<wagame::EventCode>(std::to_underlying(code)), .payload = header_payload(code, payload)};
}

sim::setup::MissionWormChoice worm_choice(const wagame::MissionWorm& worm) {
    const wagame::SpawnPoint spawn = worm.spawn.value_or(wagame::SpawnPoint{});
    return {.health = worm.initial_health,
            .must_survive = worm.vital,
            .fixed_weapon = worm.fixed_weapon,
            .action_radius = worm.action_radius,
            .artillery = worm.artillery_mode,
            .poison = worm.poison,
            .has_start = worm.has_spawn,
            .start_x = spawn.x,
            .start_y = spawn.y};
}

wagame::MissionWorm header_worm(const sim::setup::MissionWormChoice& worm) {
    wagame::MissionWorm out{.initial_health = worm.health,
                            .vital = worm.must_survive,
                            .fixed_weapon = worm.fixed_weapon,
                            .action_radius = worm.action_radius,
                            .artillery_mode = worm.artillery,
                            .poison = worm.poison,
                            .has_spawn = worm.has_start,
                            .spawn = std::nullopt};
    if (worm.has_start != 0) {
        out.spawn = wagame::SpawnPoint{.x = worm.start_x, .y = worm.start_y};
    }

    return out;
}

template <typename To, typename From>
To bytes_as(const From& from) {
    return std::bit_cast<To>(from);
}

}  // namespace

sim::setup::MissionChoice mission_choice(const wagame::MissionSetup& setup, wagame::BodyKind kind) {
    sim::setup::MissionChoice mission;
    const wagame::MissionState& state = setup.state;
    mission.win_condition =
        kind == wagame::BodyKind::MISSION ? sim::WinCondition::PLAYERS_VS_COMPUTER : sim::WinCondition::PLAYERS_SURVIVE;
    mission.winning_condition = setup.winning_condition.value_or(-1);
    mission.match_seed = setup.seed;

    for (const auto& name : setup.player_names) {
        mission.participant_names.push_back(name.bytes);
    }

    for (std::size_t team = 0; team < state.teams.size(); ++team) {
        mission.team_bytes[team] = state.teams[team].unknown_1;
        std::ranges::transform(state.teams[team].worms, mission.worms[team].begin(), worm_choice);
    }

    mission.first_alliance = state.lead;

    for (const wagame::MissionAlliance& alliance : state.alliances) {
        mission.alliances.push_back({.opening_team = alliance.first_team,
                                     .unused_1 = 0,
                                     .ammo = bytes_as<std::array<std::int16_t, 71>>(alliance.ammo),
                                     .delays = bytes_as<std::array<std::int16_t, 71>>(alliance.delays)});
    }

    for (const wagame::TimedEvent& event : state.events) {
        mission.events.push_back(
            {.turn = event.turn, .code = code_of(event.event.code), .payload = record_payload(event.event.payload)});
    }

    for (const wagame::MissionEvent& step : state.sequence) {
        mission.steps.push_back({.code = code_of(step.code), .payload = record_payload(step.payload)});
    }

    mission.fixed_wind = state.value_byte < 0;
    mission.max_wind = mission.fixed_wind ? static_cast<std::int16_t>(state.value_word) : state.value_byte;
    mission.friction_percent = state.percent;
    mission.start_wait_seconds = state.unknown_1;
    mission.lag_wait_seconds = state.unknown_2;
    mission.weapon_parameters = state.unknown_3;
    std::ranges::copy(state.unknown_4, mission.rules.begin());
    mission.rules[BUILD_BYTE] = state.build_byte.value_or(0);
    std::ranges::copy(state.unknown_5, mission.rules.begin() + RULES_AFTER_BUILD);
    return mission;
}

wagame::MissionSetup mission_setup(const sim::setup::MissionChoice& mission) {
    wagame::MissionSetup setup;
    setup.winning_condition = mission.winning_condition;
    setup.seed = mission.match_seed;

    for (const auto& name : mission.participant_names) {
        setup.player_names.push_back({.bytes = name});
    }

    wagame::MissionState& state = setup.state;

    for (std::size_t team = 0; team < state.teams.size(); ++team) {
        state.teams[team].unknown_1 = mission.team_bytes[team];
        std::ranges::transform(mission.worms[team], state.teams[team].worms.begin(), header_worm);
    }

    state.lead = mission.first_alliance;

    for (const sim::AllianceRow& row : mission.alliances) {
        state.alliances.push_back({.first_team = row.opening_team,
                                   .ammo = bytes_as<std::array<std::uint8_t, 0x8E>>(row.ammo),
                                   .delays = bytes_as<std::array<std::uint8_t, 0x8E>>(row.delays)});
    }

    for (const sim::MissionEvent& event : mission.events) {
        state.events.push_back({.turn = event.turn, .event = header_event(event.code, event.payload)});
    }

    for (const sim::MissionStep& step : mission.steps) {
        state.sequence.push_back(header_event(step.code, step.payload));
    }

    // A fixed wind is written as a negative byte and the word; otherwise the
    // byte is the wind.
    state.value_byte = mission.fixed_wind ? std::int8_t{-1} : static_cast<std::int8_t>(mission.max_wind);
    state.value_word = mission.fixed_wind ? static_cast<std::uint16_t>(mission.max_wind) : std::uint16_t{0};
    state.percent = mission.friction_percent;
    state.unknown_1 = mission.start_wait_seconds;
    state.unknown_2 = mission.lag_wait_seconds;
    state.unknown_3 = mission.weapon_parameters;
    std::copy_n(mission.rules.begin(), RULES_BEFORE_BUILD, state.unknown_4.begin());
    std::copy_n(mission.rules.begin() + RULES_AFTER_BUILD, state.unknown_5.size(), state.unknown_5.begin());
    return setup;
}

wagame::BodyKind mission_kind(const sim::setup::MissionChoice& mission) {
    return mission.win_condition == sim::WinCondition::PLAYERS_SURVIVE ? wagame::BodyKind::MISSION_CONDITION_1_OR_3
                                                                       : wagame::BodyKind::MISSION;
}

}  // namespace wh::match_setup
