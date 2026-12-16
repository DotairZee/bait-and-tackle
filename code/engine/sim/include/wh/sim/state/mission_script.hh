// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's script as the match keeps it: the event queue, whose entries
// run at a turn, and the setup queue (the .wam file's sequence), whose steps
// run one after another and may wait. Both come from the settings block's
// mission records (SettingsBlock::mission_queues); docs/formats/assets/missions.md
// says what each code's keys are in the file.
#pragma once

#include <wh/ids/weapon.hh>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

// What an entry does. 1 to 7 are shared by both queues; 8 to 14 run only from
// the event queue and 15 to 18 only from the setup queue.
enum class ScriptCode : std::int32_t {
    NONE = 0,
    PLACE_MINE = 1,
    PLACE_DRUM = 2,
    PLACE_WEAPON_CRATE = 3,
    PLACE_HEALTH_CRATE = 4,
    PLACE_TARGET = 5,
    END_ROUND = 6,
    SHOW_TEXT = 7,
    // The Indian Nuclear Test's effects without the worm: the water rises,
    // the screen flashes and every worm is poisoned.
    NUCLEAR_TEST = 8,
    EARTHQUAKE = 9,
    RAIN = 10,
    SUDDEN_DEATH = 11,
    // The setup queue waits while the flag is set.
    SET_FLAG = 12,
    CLEAR_FLAG = 13,
    JUMP_TO_TURN = 14,
    // Waits until no crate the mission counts is on the map.
    WAIT_FOR_CRATES = 15,
    // Waits until no target the mission counts is on the map.
    WAIT_FOR_TARGETS = 16,
    RESTART_SEQUENCE = 17,
    WAIT_FOR_TURN = 18,
};

inline constexpr std::size_t SCRIPT_PAYLOAD_SIZE = 0x80;
using ScriptPayload = std::array<std::uint8_t, SCRIPT_PAYLOAD_SIZE>;

// An event queue entry (0x88 bytes): it runs when the turn count reaches
// `turn`.
struct MissionEvent {
    std::int32_t turn = 0;
    ScriptCode code = ScriptCode::NONE;
    ScriptPayload payload{};

    friend bool operator==(const MissionEvent&, const MissionEvent&) = default;
};

static_assert(sizeof(MissionEvent) == 0x88 && offsetof(MissionEvent, payload) == 8);

// A setup queue step (0x84 bytes).
struct MissionStep {
    ScriptCode code = ScriptCode::NONE;
    ScriptPayload payload{};

    friend bool operator==(const MissionStep&, const MissionStep&) = default;
};

static_assert(sizeof(MissionStep) == 0x84 && offsetof(MissionStep, payload) == 4);

// The records' place in SettingsBlock::mission_queues: 128 events, then 128
// steps.
inline constexpr std::size_t MISSION_QUEUE_LENGTH = 128;
inline constexpr std::size_t MISSION_STEPS_OFFSET = MISSION_QUEUE_LENGTH * sizeof(MissionEvent);

// The payloads, by code. A position's x below 0 asks for a place the match
// picks, as it does for a dropped crate.

// PLACE_MINE, PLACE_DRUM.
struct ScriptObject {
    std::int16_t x;
    std::int16_t y;
    std::int32_t on_ground;  // nonzero: it settles on the ground below
};

static_assert(sizeof(ScriptObject) == 8);

// PLACE_WEAPON_CRATE.
struct ScriptWeaponCrate {
    std::int32_t bonus_points;
    std::int32_t bonus_turn_extension;
    std::int16_t x;
    std::int16_t y;
    ids::Weapon weapon;
    std::int32_t ammo;
    std::int32_t on_ground;
    std::int32_t marked;  // the mission counts it
    std::int32_t vital;   // the round ends when it is gone
};

static_assert(sizeof(ScriptWeaponCrate) == 0x20 && offsetof(ScriptWeaponCrate, weapon) == 0x0C &&
              offsetof(ScriptWeaponCrate, vital) == 0x1C);

// PLACE_HEALTH_CRATE.
struct ScriptHealthCrate {
    std::int32_t bonus_points;
    std::int32_t bonus_turn_extension;
    std::int16_t x;
    std::int16_t y;
    std::int32_t health;
    std::int32_t on_ground;
    std::int32_t marked;
    std::int32_t vital;
};

static_assert(sizeof(ScriptHealthCrate) == 0x1C && offsetof(ScriptHealthCrate, vital) == 0x18);

// PLACE_TARGET.
struct ScriptTarget {
    std::int32_t bonus_points;
    std::int32_t bonus_turn_extension;
    std::int16_t x;
    std::int16_t y;
    std::int32_t target_type;
    std::int32_t fall_speed;    // its parachute brakes less the higher it is
    std::int32_t fuse_seconds;  // 0 from every .wam file
    std::int32_t on_ground;
    std::int32_t marked;
    std::int32_t vital;
};

static_assert(sizeof(ScriptTarget) == 0x24 && offsetof(ScriptTarget, on_ground) == 0x18 &&
              offsetof(ScriptTarget, vital) == 0x20);

// SHOW_TEXT: the line, in the game's code page, ending in a NUL.
using ScriptText = ScriptPayload;

// JUMP_TO_TURN, WAIT_FOR_TURN.
struct ScriptTurn {
    std::int32_t turn;
};

// A payload read as the layout of its code.
template <typename T>
[[nodiscard]] T script_payload(const ScriptPayload& payload) {
    static_assert(sizeof(T) <= SCRIPT_PAYLOAD_SIZE);
    std::array<std::uint8_t, sizeof(T)> bytes{};
    for (std::size_t index = 0; index < sizeof(T); ++index) {
        bytes.at(index) = payload.at(index);
    }

    return std::bit_cast<T>(bytes);
}

}  // namespace wh::sim
