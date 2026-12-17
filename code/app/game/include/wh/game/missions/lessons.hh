// SPDX-License-Identifier: GPL-3.0-or-later
// The game's training lessons and missions as the app offers them: each
// .wam file in the game folder's Data\Mission, with its title and briefing in
// the game's own words, and the choices that start one for a saved team.
#pragma once

#include <wh/assets/game_files/mission.hh>
#include <wh/assets/game_files/team.hh>
#include <wh/match_setup/mission_request.hh>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace wh::game {

// The highest file number looked for: the training files go to 16 and the
// missions to 33.
inline constexpr std::int32_t LAST_LESSON_FILE = 40;

struct Lesson {
    assets::MissionKind kind = assets::MissionKind::TRAINING;
    std::int32_t file_number = 0;  // TrainingN.wam, MissionN.wam
    std::string title;
    std::string briefing;
    // Whether the computer plays teams in it, which the app can't yet.
    bool has_computer_teams = false;
    // Its file's WinningCondition, which judges a mission won
    // (mission_won).
    std::int32_t winning_condition = 0;

    friend bool operator==(const Lesson&, const Lesson&) = default;
};

// The lessons of `kind` whose files read, by file number.
[[nodiscard]] std::vector<Lesson> list_lessons(const std::filesystem::path& game_folder, assets::MissionKind kind);

// What starts the lesson `file_number` of `kind` for `team`, the saved
// team at `store_index`, on `rolling_seed`: a mission at the team's failed
// attempts at it. Fails with the reason when the file doesn't read.
[[nodiscard]] std::expected<match_setup::MissionChoices, std::string> lesson_choices(
    const std::filesystem::path& game_folder, assets::MissionKind kind, std::int32_t file_number,
    const assets::Team& team, std::int8_t store_index, std::uint32_t rolling_seed);

}  // namespace wh::game
