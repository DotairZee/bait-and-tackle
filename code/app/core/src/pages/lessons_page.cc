// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/lessons_page.hh>

#include <wh/game/missions/lesson_results.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace wh::app {

namespace {

constexpr std::string_view PLAY_ACTION = "lesson:play:";
constexpr std::string_view ROW_ID = "lesson-";

std::string play_action(std::size_t row) { return std::format("{}{}", PLAY_ACTION, row); }

bool is_mission(const game::Lesson& lesson) {
    return lesson.kind == assets::MissionKind::MISSION && lesson.file_number >= 0 &&
           lesson.file_number < game::MISSION_COUNT;
}

bool is_basic(const game::Lesson& lesson) {
    return lesson.kind == assets::MissionKind::TRAINING && lesson.file_number >= 1 &&
           lesson.file_number <= game::LAST_BASIC_LESSON;
}

bool is_event(const game::Lesson& lesson) {
    return lesson.kind == assets::MissionKind::TRAINING && lesson.file_number >= game::FIRST_TRAINING_EVENT &&
           lesson.file_number <= game::LAST_TRAINING_EVENT;
}

// A training event's slot among the team's training scores and medals.
std::size_t event_slot(const game::Lesson& lesson) {
    return static_cast<std::size_t>(lesson.file_number - (game::FIRST_TRAINING_EVENT - 1));
}

bool locked(const LessonsShown& shown, const game::Lesson& lesson) {
    if (shown.team == nullptr) {
        return false;
    }

    if (is_mission(lesson)) {
        return !game::mission_open(*shown.team, lesson.file_number);
    }

    return lesson.kind == assets::MissionKind::TRAINING && !game::lesson_open(*shown.team, lesson.file_number);
}

// The team's medal for the lesson.
assets::Medal medal_of(const LessonsShown& shown, const game::Lesson& lesson) {
    if (shown.team == nullptr) {
        return assets::Medal::NONE;
    }

    if (is_mission(lesson)) {
        return shown.team->missions.at(static_cast<std::size_t>(lesson.file_number)).medal;
    }

    if (is_event(lesson)) {
        const std::int8_t medal = shown.team->training_medals.at(event_slot(lesson));
        return medal > 0 ? static_cast<assets::Medal>(medal) : assets::Medal::NONE;
    }

    return assets::Medal::NONE;
}

std::string_view medal_word(assets::Medal medal) {
    switch (medal) {
    case assets::Medal::BRONZE:
        return "Bronze";
    case assets::Medal::SILVER:
        return "Silver";
    case assets::Medal::GOLD:
        return "Gold";
    default:
        return {};
    }
}

std::string row_status(const LessonsShown& shown, const game::Lesson& lesson) {
    if (locked(shown, lesson)) {
        return "LOCKED";
    }

    std::string word(medal_word(medal_of(shown, lesson)));
    std::ranges::transform(word, word.begin(), [](char letter) {
        return letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    });
    return word;
}

// What the team has of the lesson, or what opens it.
std::string progress(const LessonsShown& shown, const game::Lesson& lesson) {
    if (shown.team == nullptr) {
        return {};
    }

    const assets::Team& team = *shown.team;
    const std::int8_t stage = team.training_medals.front();
    if (is_mission(lesson)) {
        if (lesson.file_number > game::next_mission(team)) {
            return "Win the missions before it to play this one.";
        }

        if (locked(shown, lesson)) {
            return stage <= 0 ? "Pass the first part of basic training, lessons 1 to 3, to play the missions."
                              : "Pass more of basic training under Training to play this one.";
        }

        const assets::TeamMission& entry = team.missions.at(static_cast<std::size_t>(lesson.file_number));
        if (entry.medal != assets::Medal::NONE) {
            return std::format("Won, with a {} medal.", medal_word(entry.medal));
        }

        return entry.failed_attempts == 0 ? std::string("Not won yet.")
                                          : std::format("Not won yet: {} failed attempt{}.", entry.failed_attempts,
                                                        entry.failed_attempts == 1 ? "" : "s");
    }

    if (is_basic(lesson)) {
        if (locked(shown, lesson)) {
            return "Pass the lessons before it to play this one.";
        }

        return stage >= game::LAST_BASIC_STAGE ? std::string("Basic training is passed.")
                                               : std::format("Basic training: {} of {} parts passed.",
                                                             std::max<std::int32_t>(stage, 0), game::LAST_BASIC_STAGE);
    }

    if (is_event(lesson)) {
        const std::int32_t best = team.training_scores.at(event_slot(lesson));
        if (best <= 0) {
            return "No time yet: the longer you last, the better the medal.";
        }

        const assets::Medal medal = medal_of(shown, lesson);
        return medal == assets::Medal::NONE
                   ? std::format("Best time: {} seconds.", best)
                   : std::format("Best time: {} seconds, for a {} medal.", best, medal_word(medal));
    }

    return {};
}

// The unlock in the words of the options it opens.
std::string_view unlock_words(assets::TeamUnlock unlock) {
    switch (unlock) {
    case assets::TeamUnlock::BLOOD:
        return "the Blood option";
    case assets::TeamUnlock::SHEEP_HEAVEN:
        return "the Sheep Heaven option";
    case assets::TeamUnlock::GOD_WORMS:
        return "the God Worms option";
    case assets::TeamUnlock::INDESTRUCTIBLE_LAND:
        return "the Indestructible Land option";
    default:
        return "a weapon editor setting";
    }
}

// The medal and the unlock a lesson gave, a sentence each.
std::string gains(assets::Medal medal, std::optional<assets::TeamUnlock> unlocked) {
    std::string words;
    if (medal != assets::Medal::NONE) {
        words = std::format("A {} medal.", medal_word(medal));
    }

    if (unlocked) {
        words += std::format("{}Unlocked {}.", words.empty() ? "" : " ", unlock_words(*unlocked));
    }

    return words;
}

}  // namespace

Toast::Words mission_result_words(std::string_view title, const game::MissionCounted& counted,
                                  std::int32_t failed_attempts) {
    if (!counted.won) {
        return {.heading = "Mission failed",
                .name = std::string(title),
                .reason =
                    std::format("{} failed attempt{} at it so far.", failed_attempts, failed_attempts == 1 ? "" : "s")};
    }

    const std::string gained = gains(counted.medal, counted.unlocked);
    return {.heading = "Mission complete",
            .name = std::string(title),
            .reason = gained.empty() ? std::string("No better medal than before.") : gained};
}

std::optional<Toast::Words> training_result_words(std::string_view title, std::int32_t file_number,
                                                  const game::TrainingCounted& counted) {
    if (!counted.counted) {
        return std::nullopt;
    }

    std::string gained = gains(counted.medal, counted.unlocked);
    if (counted.stage) {
        const std::string stage =
            *counted.stage < game::LAST_BASIC_STAGE
                ? std::format("Basic training: {} of {} parts passed.", *counted.stage, game::LAST_BASIC_STAGE)
                : std::string("Basic training is passed: the missions are open.");
        gained = gained.empty() ? stage : std::format("{} {}", stage, gained);
    }

    if (file_number >= game::FIRST_TRAINING_EVENT) {
        const std::string time = std::format("{} seconds{}.", counted.seconds, counted.best ? ", your best" : "");
        return Toast::Words{.heading = "Training over",
                            .name = std::string(title),
                            .reason = gained.empty() ? time : std::format("{} {}", time, gained)};
    }

    return Toast::Words{.heading = counted.passed ? "Lesson passed" : "Lesson not passed",
                        .name = std::string(title),
                        .reason = gained};
}

rmlui::PageValues lessons_values(const LessonsShown& shown) {
    rmlui::PageRows rows;
    rows.reserve(shown.lessons.size());
    for (std::size_t row = 0; row < shown.lessons.size(); ++row) {
        const game::Lesson& lesson = shown.lessons[row];
        rows.push_back({{"title", lesson.title},
                        {"number", std::format("{}", row + 1)},
                        {"action", play_action(row)},
                        {"status", row_status(shown, lesson)},
                        {"locked", locked(shown, lesson)}});
    }

    rmlui::PageValues values{
        {"rows", std::move(rows)},    {"listed", !shown.lessons.empty()},
        {"no_game", !shown.has_game}, {"empty", shown.has_game && shown.lessons.empty()},
        {"team", shown.team_name},    {"no_team", shown.team_name.empty()},
        {"lit", std::string()},
    };
    values.merge(lesson_card_values(shown, std::nullopt));
    return values;
}

rmlui::PageValues lesson_card_values(const LessonsShown& shown, std::optional<std::size_t> row) {
    if (!row || *row >= shown.lessons.size()) {
        return {{"card", false},
                {"card_title", std::string()},
                {"card_briefing", std::string()},
                {"card_progress", std::string()},
                {"card_action", std::string()}};
    }

    const game::Lesson& lesson = shown.lessons[*row];
    const bool playable = !shown.team_name.empty() && !locked(shown, lesson);
    return {{"card", true},
            {"card_title", lesson.title},
            {"card_briefing", lesson.briefing},
            {"card_progress", progress(shown, lesson)},
            {"card_action", playable ? play_action(*row) : std::string()}};
}

std::string lesson_row_id(std::size_t row) { return std::format("{}{}", ROW_ID, row); }

std::expected<void, std::string> add_lessons_model(rmlui::UI& ui) {
    return ui.add_model(LESSONS_MODEL, lessons_values({}));
}

void show_lessons(rmlui::UI& ui, const LessonsShown& shown, std::optional<std::size_t> row) {
    rmlui::PageValues values = lessons_values(shown);
    for (auto& [name, value] : lesson_card_values(shown, row)) {
        values.insert_or_assign(name, std::move(value));
    }

    for (const auto& [name, value] : values) {
        if (const auto set = ui.set_value(LESSONS_MODEL, name, value); !set) {
            spdlog::error("the lessons' page can't show {}: {}", name, set.error());
        }
    }
}

void show_lesson_card(rmlui::UI& ui, const LessonsShown& shown, std::size_t row) {
    for (const auto& [name, value] : lesson_card_values(shown, row)) {
        if (const auto set = ui.set_value(LESSONS_MODEL, name, value); !set) {
            spdlog::error("the lessons' card can't show {}: {}", name, set.error());
        }
    }
}

std::optional<std::size_t> lesson_chosen(std::string_view action) {
    if (!action.starts_with(PLAY_ACTION)) {
        return std::nullopt;
    }

    const std::string_view digits = action.substr(PLAY_ACTION.size());
    std::size_t row = 0;
    const char* const end = std::to_address(digits.end());
    const auto [parsed, error] = std::from_chars(std::to_address(digits.begin()), end, row);
    if (error != std::errc() || parsed != end || digits.empty()) {
        return std::nullopt;
    }

    return row;
}

}  // namespace wh::app
