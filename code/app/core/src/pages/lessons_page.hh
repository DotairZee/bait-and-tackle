// SPDX-License-Identifier: GPL-3.0-or-later
// The Training and Missions pages (pages/training.rml, pages/missions.rml):
// the game's training lessons or its missions, a row each, and a card with
// the lit one's briefing and the team that plays it. Both pages read one
// model: the menu shows one page at a time, and the app fills the model with
// the lessons of the page shown. A mission is a lesson of its own kind here,
// as game::Lesson has it.
#pragma once

#include <overlays/toast.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/game/missions/lesson_results.hh>
#include <wh/game/missions/lessons.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace wh::app {

// The data model the Training and Missions pages read.
inline constexpr std::string_view LESSONS_MODEL = "lessons";

// What the page shows.
struct LessonsShown {
    // Whether the game's folder is set and holds the game's files.
    bool has_game = false;
    std::span<const game::Lesson> lessons;
    // The saved team that plays a lesson, empty when there is none.
    std::string team_name;
    // That team as saved, whose medals and progress the rows show; none
    // when there is no team.
    const assets::Team* team = nullptr;
};

// The page's values: `rows`, a row a lesson with its `title`, `number`, "1"
// for the first row, the `action` that plays it, its `status`, the team's
// medal for it or LOCKED, and `locked`, whether the team may not start it
// yet (game::mission_open, game::lesson_open); `listed`, whether there
// is a row; `no_game`, whether the game's folder is to be set first; `empty`,
// whether the folder has no lesson; `team`, the team that plays one, and
// `no_team`, whether there is none to play; `lit`, which the lit row's
// `focus-shows` sets to its action; and the card's values with no lesson
// lit (lesson_card_values).
[[nodiscard]] rmlui::PageValues lessons_values(const LessonsShown& shown);

// The card's values for row `row`: `card`, whether it shows a lesson;
// `card_title` and `card_briefing`, the lesson's; `card_progress`, what the
// team has of it, or what opens it; `card_action`, the action that plays it,
// empty without a team or while it is locked. Without such a row, no card.
[[nodiscard]] rmlui::PageValues lesson_card_values(const LessonsShown& shown, std::optional<std::size_t> row);

// The id of the page's row `row`, counted from 0 from the top.
[[nodiscard]] std::string lesson_row_id(std::size_t row);

// The pages' model, with nothing listed. Made once, before a page
// that reads it shows.
[[nodiscard]] std::expected<void, std::string> add_lessons_model(rmlui::UI& ui);

// The page shows `shown`, and the card the lesson of row `row`.
void show_lessons(rmlui::UI& ui, const LessonsShown& shown, std::optional<std::size_t> row);

// The card shows the lesson of row `row`, the list as it was.
void show_lesson_card(rmlui::UI& ui, const LessonsShown& shown, std::size_t row);

// What the toast says after a mission played: won or failed, its title,
// and the medal or unlock it gave, or the team's failed attempts at it now.
[[nodiscard]] Toast::Words mission_result_words(std::string_view title, const game::MissionCounted& counted,
                                                std::int32_t failed_attempts);

// What the toast says after a training lesson played: a basic training
// lesson passed or not, or a training event's time, with the stage, medal
// or unlock it gave. None for a round that didn't count.
[[nodiscard]] std::optional<Toast::Words> training_result_words(std::string_view title, std::int32_t file_number,
                                                                const game::TrainingCounted& counted);

// The row whose lesson a page's action asks to play, counted from 0; none
// for any other action.
[[nodiscard]] std::optional<std::size_t> lesson_chosen(std::string_view action);

}  // namespace wh::app
