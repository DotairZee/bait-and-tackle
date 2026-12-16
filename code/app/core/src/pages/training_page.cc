// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/training_page.hh>

#include <spdlog/spdlog.h>

#include <charconv>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <system_error>

namespace wh::app {

namespace {

constexpr std::string_view PLAY_ACTION = "training:play:";
constexpr std::string_view ROW_ID = "lesson-";

std::string play_action(std::size_t row) { return std::format("{}{}", PLAY_ACTION, row); }

}  // namespace

rmlui::PageValues training_values(const TrainingShown& shown) {
    rmlui::PageRows rows;
    rows.reserve(shown.lessons.size());
    for (std::size_t row = 0; row < shown.lessons.size(); ++row) {
        rows.push_back({{"title", shown.lessons[row].title},
                        {"number", std::format("{}", row + 1)},
                        {"action", play_action(row)}});
    }

    rmlui::PageValues values{
        {"rows", std::move(rows)},    {"listed", !shown.lessons.empty()},
        {"no_game", !shown.has_game}, {"empty", shown.has_game && shown.lessons.empty()},
        {"team", shown.team_name},    {"no_team", shown.team_name.empty()},
        {"lit", std::string()},
    };
    values.merge(training_card_values(shown, std::nullopt));
    return values;
}

rmlui::PageValues training_card_values(const TrainingShown& shown, std::optional<std::size_t> row) {
    if (!row || *row >= shown.lessons.size()) {
        return {{"card", false},
                {"card_title", std::string()},
                {"card_briefing", std::string()},
                {"card_action", std::string()}};
    }

    const game::Lesson& lesson = shown.lessons[*row];
    return {{"card", true},
            {"card_title", lesson.title},
            {"card_briefing", lesson.briefing},
            {"card_action", shown.team_name.empty() ? std::string() : play_action(*row)}};
}

std::string lesson_row_id(std::size_t row) { return std::format("{}{}", ROW_ID, row); }

std::expected<void, std::string> add_training_model(rmlui::UI& ui) {
    return ui.add_model(TRAINING_MODEL, training_values({}));
}

void show_training(rmlui::UI& ui, const TrainingShown& shown, std::optional<std::size_t> row) {
    rmlui::PageValues values = training_values(shown);
    for (auto& [name, value] : training_card_values(shown, row)) {
        values.insert_or_assign(name, std::move(value));
    }

    for (const auto& [name, value] : values) {
        if (const auto set = ui.set_value(TRAINING_MODEL, name, value); !set) {
            spdlog::error("the Training page can't show {}: {}", name, set.error());
        }
    }
}

void show_training_card(rmlui::UI& ui, const TrainingShown& shown, std::size_t row) {
    for (const auto& [name, value] : training_card_values(shown, row)) {
        if (const auto set = ui.set_value(TRAINING_MODEL, name, value); !set) {
            spdlog::error("the Training page's card can't show {}: {}", name, set.error());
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
