// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/missions/lessons.hh>

#include <resources/match_language.hh>

#include <wh/assets/text/language.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/missions/lesson_results.hh>
#include <wh/match_setup/live_request.hh>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace wh::game {

namespace {

constexpr std::string_view DATA_FOLDER = "DATA";

// A training lesson reads as WA.exe reads one, at its training attempts; a
// mission at the team's failed attempts, which bring in the script's
// entries for a team that keeps failing it.
std::expected<assets::MissionFile, std::string> read_lesson(const filesystem::GameFolder& folder,
                                                            assets::MissionKind kind, std::int32_t file_number,
                                                            std::int32_t failed_attempts = 0) {
    const std::string path = assets::mission_file_path(DATA_FOLDER, kind, file_number);
    const auto bytes = folder.read(path);
    if (!bytes) {
        return std::unexpected(path + " doesn't open");
    }

    const bool training = kind == assets::MissionKind::TRAINING;
    auto file = assets::read_mission(
        *bytes, {.kind = kind, .failed_attempts = training ? assets::TRAINING_ATTEMPTS : failed_attempts});
    if (!file) {
        return std::unexpected(path + " doesn't read");
    }

    return std::move(*file);
}

}  // namespace

std::vector<Lesson> list_lessons(const std::filesystem::path& game_folder, assets::MissionKind kind) {
    const filesystem::GameFolder folder(game_folder);
    const MatchLanguage language(folder, assets::BASE_LANGUAGE, match_setup::LIVE_LOGIC_VERSION);
    std::vector<Lesson> lessons;

    for (std::int32_t number = 0; number <= LAST_LESSON_FILE; ++number) {
        const auto file = read_lesson(folder, kind, number);
        if (!file) {
            continue;
        }

        const std::int32_t name = file->description_name;
        lessons.push_back({.kind = kind,
                           .file_number = number,
                           .title = language.words(assets::mission_title(kind, name, true)),
                           .briefing = language.words(assets::mission_briefing(kind, name)),
                           .has_computer_teams = !file->cpu_teams.empty(),
                           .winning_condition = file->overrides.winning_condition});
    }

    return lessons;
}

std::expected<match_setup::MissionChoices, std::string> lesson_choices(
    const std::filesystem::path& game_folder, assets::MissionKind kind, std::int32_t file_number,
    const assets::Team& team, std::int8_t store_index, std::uint32_t rolling_seed) {
    const filesystem::GameFolder folder(game_folder);
    const bool counted = kind == assets::MissionKind::MISSION && file_number >= 0 && file_number < MISSION_COUNT;
    const std::int32_t failed_attempts =
        counted ? team.missions.at(static_cast<std::size_t>(file_number)).failed_attempts : 0;
    auto file = read_lesson(folder, kind, file_number, failed_attempts);
    if (!file) {
        return std::unexpected(std::move(file).error());
    }

    // The texts a lesson's script shows, in the game's words, kept for as
    // long as the choices are.
    auto language =
        std::make_shared<const MatchLanguage>(folder, assets::BASE_LANGUAGE, match_setup::LIVE_LOGIC_VERSION);
    return match_setup::MissionChoices{.kind = kind,
                                       .file = std::move(*file),
                                       .human = {.team = team,
                                                 .store_index = store_index,
                                                 .alliance = 0,
                                                 .worm_count = 1,
                                                 .handicap = 0,
                                                 .player = std::nullopt},
                                       .text = [language](assets::LanguageString key) { return language->words(key); },
                                       .speech_bank = std::string(assets::BASE_LANGUAGE),
                                       .rolling_seed = rolling_seed,
                                       .host = {}};
}

}  // namespace wh::game
