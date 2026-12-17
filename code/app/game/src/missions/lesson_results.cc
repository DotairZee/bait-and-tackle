// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/missions/lesson_results.hh>

#include <wh/sim/messages/player_command.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace wh::game {

namespace {

using assets::Medal;
using assets::TeamUnlock;
using sim::EndState;

// A mission's failed attempts stop at this, the most a signed byte holds.
constexpr std::uint8_t MOST_FAILED_ATTEMPTS = 0x7F;
// Won after this many failed attempts at most, a mission gives silver.
constexpr std::uint8_t SILVER_ATTEMPTS = 3;
// The missions each part of basic training opens, from mission 0.
constexpr std::int32_t MISSIONS_A_STAGE = 11;
// The lessons of each part of basic training.
constexpr std::int32_t LESSONS_A_STAGE = 3;
// The milliseconds of a training event's second.
constexpr std::int32_t MS_A_SECOND = 1000;

// The unlock a won mission grants, by mission.
struct MissionUnlock {
    std::int32_t mission = 0;
    TeamUnlock unlock = TeamUnlock::BLOOD;
};

constexpr std::array<MissionUnlock, 7> MISSION_UNLOCKS{{
    {.mission = 3, .unlock = TeamUnlock::WEAPON_EDITOR_03},
    {.mission = 7, .unlock = TeamUnlock::WEAPON_EDITOR_07},
    {.mission = 12, .unlock = TeamUnlock::WEAPON_EDITOR_04},
    {.mission = 15, .unlock = TeamUnlock::WEAPON_EDITOR_05},
    {.mission = 19, .unlock = TeamUnlock::WEAPON_EDITOR_06},
    {.mission = 24, .unlock = TeamUnlock::INDESTRUCTIBLE_LAND},
    {.mission = LAST_MISSION, .unlock = TeamUnlock::WEAPON_EDITOR_11},
}};

// A training event's medals, the least whole seconds each needs, and the
// unlock its gold grants, by its slot: the event's file number less 10.
// Slot 0 is basic training's, which has none. WA.exe keeps these in four
// tables of six; for slot 6, Training16.wam, it reads each table's next
// entry, the first of the table after it: no unlock, gold and silver at no
// time, and the bronze a figure no time reaches.
struct EventMedals {
    std::int32_t gold = 0;
    std::int32_t silver = 0;
    std::int32_t bronze = 0;
    std::optional<TeamUnlock> unlock;
};

constexpr std::int32_t UNREACHED_BRONZE = 0x6961'7254;

constexpr std::array<EventMedals, 7> EVENT_MEDALS{{
    {.gold = 0, .silver = 0, .bronze = 0, .unlock = std::nullopt},
    {.gold = 210, .silver = 150, .bronze = 90, .unlock = TeamUnlock::WEAPON_EDITOR_10},
    {.gold = 150, .silver = 120, .bronze = 80, .unlock = TeamUnlock::WEAPON_EDITOR_11},
    {.gold = 270, .silver = 180, .bronze = 90, .unlock = TeamUnlock::GOD_WORMS},
    {.gold = 210, .silver = 150, .bronze = 80, .unlock = TeamUnlock::WEAPON_EDITOR_09},
    {.gold = 150, .silver = 120, .bronze = 90, .unlock = TeamUnlock::INDESTRUCTIBLE_LAND},
    {.gold = 0, .silver = 0, .bronze = UNREACHED_BRONZE, .unlock = std::nullopt},
}};

// Basic training's lessons that end each of its parts, and the stage each
// takes the team to.
constexpr std::int32_t FIRST_PART_END = 3;
constexpr std::int32_t SECOND_PART_END = 6;
constexpr std::int8_t FIRST_STAGE = 1;
constexpr std::int8_t SECOND_STAGE = 2;

// The medal as the game compares it, a signed dword.
std::int32_t medal_value(Medal medal) { return std::bit_cast<std::int32_t>(std::to_underlying(medal)); }

// `unlock` granted, and whether the file didn't have it.
std::optional<TeamUnlock> grant(assets::TeamFile& file, TeamUnlock unlock) {
    if (file.unlocks.has(unlock)) {
        return std::nullopt;
    }

    file.unlocks.set(unlock, true);
    return unlock;
}

// Whether a team stands: its worms have health left and it isn't eliminated.
bool stands(const sim::TeamResults& team) {
    // The game adds the healths up in 32 bits; no team holds enough health
    // to wrap them.
    std::int64_t health = 0;
    for (const sim::WormResults& worm : team.worms) {
        health += worm.health;
    }

    return health > 0 && team.eliminated == 0;
}

std::int8_t alliance_of(const LessonEnd& end, std::size_t team) {
    return team < end.alliances.size() ? end.alliances[team] : std::int8_t{0};
}

// Whether a team of the player's alliance stands, or (`players` false) one
// of the others.
bool side_stands(const LessonEnd& end, bool players) {
    for (std::size_t team = 0; team < end.results.teams.size(); ++team) {
        if ((alliance_of(end, team) == 0) == players && stands(end.results.teams[team])) {
            return true;
        }
    }

    return false;
}

// Whether the player's team, the first, was eliminated.
bool player_eliminated(const sim::RoundResults& results) {
    return !results.teams.empty() && results.teams.front().eliminated == 1;
}

bool fault(EndState state) {
    return state == EndState::FAULT || state == EndState::UNKNOWN_7 || state == EndState::PLAYBACK_SETTLED ||
           state == EndState::UNKNOWN_9;
}

bool not_ended(EndState state) { return state == EndState::PLAYING || state == EndState::QUIT; }

std::int8_t basic_stage(const assets::Team& team) { return team.training_medals.front(); }

}  // namespace

bool mission_won(const LessonEnd& end, std::int32_t winning_condition) {
    const EndState state = end.results.end_state;
    if (not_ended(state) || state == EndState::DRAW || fault(state) || player_eliminated(end.results)) {
        return false;
    }

    switch (winning_condition) {
    case 0:
        return !side_stands(end, false);
    case 1:
        return state == EndState::GAME_OVER;
    case 2:
        return side_stands(end, true) && state != EndState::GAME_OVER;
    case 3:
        return state == EndState::ENDED_BY_SCRIPT;
    default:
        return false;
    }
}

MissionCounted count_mission(assets::TeamFile& file, std::size_t place, std::int32_t mission, bool won) {
    assets::TeamMission& entry = file.teams.at(place).missions.at(static_cast<std::size_t>(mission));
    MissionCounted counted{.won = won, .medal = Medal::NONE, .unlocked = std::nullopt};
    if (!won) {
        if (entry.failed_attempts < MOST_FAILED_ATTEMPTS) {
            ++entry.failed_attempts;
        }

        return counted;
    }

    const std::int32_t held = medal_value(entry.medal);
    if (entry.medal != Medal::GOLD) {
        if (entry.failed_attempts == 0) {
            counted.medal = Medal::GOLD;
        } else if (entry.failed_attempts <= SILVER_ATTEMPTS) {
            counted.medal = held < medal_value(Medal::SILVER) ? Medal::SILVER : Medal::NONE;
        } else {
            counted.medal = held == 0 ? Medal::BRONZE : Medal::NONE;
        }
    }

    if (counted.medal != Medal::NONE) {
        entry.medal = counted.medal;
    }

    entry.failed_attempts = 0;
    if (file.missions_won < mission + 1) {
        file.missions_won = static_cast<std::int8_t>(mission + 1);
    }

    const auto unlock =
        std::ranges::find(MISSION_UNLOCKS, mission, [](const MissionUnlock& row) { return row.mission; });
    if (unlock != MISSION_UNLOCKS.end()) {
        counted.unlocked = grant(file, unlock->unlock);
    }

    return counted;
}

TrainingCounted count_training(assets::TeamFile& file, std::size_t place, std::int32_t file_number,
                               const LessonEnd& end) {
    const EndState state = end.results.end_state;
    TrainingCounted counted;
    if (not_ended(state) || state == EndState::DRAW || player_eliminated(end.results)) {
        return counted;
    }

    counted.counted = true;
    assets::Team& team = file.teams.at(place);
    std::int8_t& stage = team.training_medals.front();
    if (file_number >= 1 && file_number <= LAST_BASIC_LESSON) {
        counted.passed = state == EndState::ENDED_BY_SCRIPT;
        if (!counted.passed) {
            return counted;
        }

        if (file_number == FIRST_PART_END && stage == 0) {
            stage = FIRST_STAGE;
            counted.stage = stage;
        } else if (file_number == SECOND_PART_END && stage < SECOND_STAGE) {
            stage = SECOND_STAGE;
            counted.stage = stage;
        } else if (file_number == LAST_BASIC_LESSON) {
            counted.unlocked = grant(file, TeamUnlock::BLOOD);
            if (stage != LAST_BASIC_STAGE) {
                stage = LAST_BASIC_STAGE;
                counted.stage = stage;
            }
        }

        return counted;
    }

    if (file_number < FIRST_TRAINING_EVENT || file_number > LAST_TRAINING_EVENT) {
        return counted;
    }

    const auto slot = static_cast<std::size_t>(file_number - (FIRST_TRAINING_EVENT - 1));
    const EventMedals& medals = EVENT_MEDALS.at(slot);
    // A 32-bit time in milliseconds, read signed and divided toward zero.
    counted.seconds = std::bit_cast<std::int32_t>(end.results.match_time_ms) / MS_A_SECOND;
    std::int32_t& longest = team.training_scores.at(slot);
    std::int8_t& medal = team.training_medals.at(slot);
    if (longest >= counted.seconds) {
        return counted;
    }

    longest = counted.seconds;
    counted.best = true;
    if (counted.seconds >= medals.gold) {
        if (medal != static_cast<std::int8_t>(Medal::GOLD)) {
            medal = static_cast<std::int8_t>(Medal::GOLD);
            counted.medal = Medal::GOLD;
            if (medals.unlock) {
                counted.unlocked = grant(file, *medals.unlock);
            }
        }
    } else if (counted.seconds >= medals.silver) {
        if (medal < static_cast<std::int8_t>(Medal::SILVER)) {
            medal = static_cast<std::int8_t>(Medal::SILVER);
            counted.medal = Medal::SILVER;
        }
    } else if (counted.seconds >= medals.bronze && medal == 0) {
        medal = static_cast<std::int8_t>(Medal::BRONZE);
        counted.medal = Medal::BRONZE;
    }

    return counted;
}

std::int32_t next_mission(const assets::Team& team) {
    for (std::int32_t mission = 0; mission < LAST_MISSION; ++mission) {
        if (team.missions.at(static_cast<std::size_t>(mission)).medal == Medal::NONE) {
            return mission;
        }
    }

    return LAST_MISSION;
}

bool mission_open(const assets::Team& team, std::int32_t mission) {
    const std::int32_t stage = basic_stage(team);
    if (mission < 0 || mission > next_mission(team) || stage * MISSIONS_A_STAGE < mission) {
        return false;
    }

    return mission != 0 || stage != 0;
}

bool lesson_open(const assets::Team& team, std::int32_t file_number) {
    if (file_number < 1 || file_number > LAST_BASIC_LESSON) {
        return true;
    }

    // Each part of basic training starts where the one before it ended.
    const std::int32_t parts = std::clamp<std::int32_t>(basic_stage(team), 0, LAST_BASIC_STAGE - 1) + 1;
    return file_number <= parts * LESSONS_A_STAGE;
}

}  // namespace wh::game
