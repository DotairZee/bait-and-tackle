// SPDX-License-Identifier: GPL-3.0-or-later
// What WA.exe's mission and training screens make of a match once it
// returns: whether the player won, and what goes into the team store (a
// mission's medal and failed attempts, the missions won, basic training's
// stage, a training event's best time and medal, and the unlocks), and which
// missions and lessons a team may start.
#pragma once

#include <wh/assets/game_files/team.hh>
#include <wh/sim/match/round_results.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace wh::game {

// The missions, Mission0.wam to Mission32.wam, and the last of them.
inline constexpr std::int32_t MISSION_COUNT = 33;
inline constexpr std::int32_t LAST_MISSION = MISSION_COUNT - 1;
// Basic training's lessons, Training1.wam to Training9.wam, and the
// training events, Training11.wam to Training16.wam.
inline constexpr std::int32_t LAST_BASIC_LESSON = 9;
inline constexpr std::int32_t FIRST_TRAINING_EVENT = 11;
inline constexpr std::int32_t LAST_TRAINING_EVENT = 16;
// A team's basic training stage once it has passed all three parts.
inline constexpr std::int8_t LAST_BASIC_STAGE = 3;

// A mission's or a training lesson's match as it returned: the round's
// results, and each team's alliance in the roster's order, the player's
// team first in alliance 0.
struct LessonEnd {
    sim::RoundResults results;
    std::vector<std::int8_t> alliances;

    friend bool operator==(const LessonEnd&, const LessonEnd&) = default;
};

// Whether the player beat a mission whose file has `winning_condition`
// (MissionOverrides::winning_condition, -1 for none of 0 to 3, which is
// never won). A round that hasn't ended, or ended in a draw or a fault, or
// whose player's team was eliminated, is lost. Then by the condition: 0,
// every team outside alliance 0 is gone; 1, the game ended over; 2, a team
// of alliance 0 stands and the game didn't end over; 3, the mission's script
// ended the round. A team stands while its worms have health left and it
// isn't eliminated.
[[nodiscard]] bool mission_won(const LessonEnd& end, std::int32_t winning_condition);

// A mission played and what the mission screen saved of it.
struct MissionCounted {
    bool won = false;
    // The medal the mission gave this time, none when it gave none or no
    // better one than the team had.
    assets::Medal medal = assets::Medal::NONE;
    // The unlock the mission granted, when the team file didn't have it.
    std::optional<assets::TeamUnlock> unlocked;

    friend bool operator==(const MissionCounted&, const MissionCounted&) = default;
};

// `mission` (0 to 32) played by the team at `place` in `file`, counted into
// it. Lost, its failed attempts go up by one, to 127 at most. Won, it gets
// a medal by them unless it has gold: gold at none, silver at 1 to 3 over
// bronze or none, bronze at more over none. Its failed attempts go back to
// none, the file's missions won counts it, and missions 4, 8, 13, 16, 20,
// 25 and 33 each grant an unlock.
[[nodiscard]] MissionCounted count_mission(assets::TeamFile& file, std::size_t place, std::int32_t mission, bool won);

// A training lesson played and what the training screen saved of it.
struct TrainingCounted {
    // Whether the round counts: not when it hasn't ended, ended in a draw,
    // or the player's team was eliminated.
    bool counted = false;
    // Basic training: whether the lesson was passed, the round ended by its
    // script.
    bool passed = false;
    // Basic training: the stage the lesson took the team to, none when it
    // stayed where it was.
    std::optional<std::int8_t> stage;
    // A training event: the round's time in whole seconds, and whether it
    // is the team's best.
    std::int32_t seconds = 0;
    bool best = false;
    // The medal a training event gave this time, none when it gave none or
    // no better one.
    assets::Medal medal = assets::Medal::NONE;
    std::optional<assets::TeamUnlock> unlocked;

    friend bool operator==(const TrainingCounted&, const TrainingCounted&) = default;
};

// The training lesson `file_number` played by the team at `place` in `file`,
// counted into it. Basic training (lessons 1 to 9) keeps a stage: passing
// lesson 3 makes it 1, lesson 6 2, lesson 9 3, which also grants Blood. A
// training event (lessons 11 to 16) keeps the team's longest time, and a new
// longest gives the medal its time reaches; gold grants that event's unlock.
[[nodiscard]] TrainingCounted count_training(assets::TeamFile& file, std::size_t place, std::int32_t file_number,
                                             const LessonEnd& end);

// The first mission the team has no medal for, as the mission screen starts
// on it: the missions up to it may be played. 32 once it has one for all of
// the first 32.
[[nodiscard]] std::int32_t next_mission(const assets::Team& team);

// Whether the mission screen lets the team start `mission`: one up to its
// next mission, within the 11 missions each part of basic training opens.
[[nodiscard]] bool mission_open(const assets::Team& team, std::int32_t mission);

// Whether the team may start the training lesson `file_number`. Basic
// training runs from the first lesson of the part its stage reached, so the
// lessons up to that part's last are open; the training events always are.
[[nodiscard]] bool lesson_open(const assets::Team& team, std::int32_t file_number);

}  // namespace wh::game
