// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/sudden_death_rows.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace wh::app {

namespace {

using match_setup::StepWay;
using sim::SuddenDeathRule;
using sim::SuddenDeathStart;

constexpr std::string_view STEP_ACTION = "sudden-death:";
constexpr std::int32_t MOST_TURNS = 20;

struct StartName {
    std::string_view name;
    // For whom its turns are counted, and how many it begins from: none for a
    // start that counts none.
    std::string_view each;
    std::int32_t turns = 0;
};

// By SuddenDeathStart.
constexpr std::array<StartName, sim::SUDDEN_DEATH_STARTS> STARTS{{
    {.name = "Round time", .each = {}},
    {.name = "Time per worm", .each = {}},
    {.name = "Turns per worm", .each = "worm", .turns = 3},
    {.name = "Turns per team", .each = "team", .turns = 10},
    {.name = "Softened time", .each = {}},
    {.name = "Stalemate", .each = "team", .turns = 2},
}};

constexpr std::array<std::pair<std::string_view, SuddenDeathRow>, 3> ROW_NAMES{{
    {"start", SuddenDeathRow::START},
    {"turns", SuddenDeathRow::TURNS},
    {"water", SuddenDeathRow::WATER},
}};

const StartName& name_of(SuddenDeathStart start) { return STARTS.at(static_cast<std::size_t>(start)); }

bool counts_turns(const SuddenDeathRule& rule) { return !name_of(rule.start).each.empty(); }

std::string start_help(SuddenDeathStart start) {
    switch (start) {
    case SuddenDeathStart::ROUND_TIME:
        return "Sudden death starts when the scheme's round time runs out, however many worms play.";
    case SuddenDeathStart::WORM_TIME:
        return "The round time grows with the worms: 8 worms play the scheme's, 16 twice as long, 80 ten times.";
    case SuddenDeathStart::WORM_TURNS:
        return "Sudden death waits until enough turns were played for every worm that started, and at least the round "
               "time.";
    case SuddenDeathStart::TEAM_TURNS:
        return "Sudden death waits until enough turns were played for every team that started, and at least the round "
               "time.";
    case SuddenDeathStart::SOFT_TIME:
        return "The round time grows more slowly than the worms: 32 worms play twice the scheme's, 72 three times.";
    case SuddenDeathStart::STALEMATE:
        return "Sudden death starts only once worms stop dying: every team took its turns and no worm died. The round "
               "time passes first.";
    }

    std::unreachable();
}

std::string turns_text(const SuddenDeathRule& rule) {
    return std::format("{} for each {}", rule.turns, name_of(rule.start).each);
}

std::string turns_help(const SuddenDeathRule& rule) {
    if (rule.start == SuddenDeathStart::STALEMATE) {
        return "How many turns each team still playing takes with no worm dying before sudden death starts.";
    }

    return std::format("How many turns are played for each {} that started before sudden death starts.",
                       name_of(rule.start).each);
}

std::string_view water_text(const SuddenDeathRule& rule) {
    return rule.water_by_round ? "After all teams" : "Every turn";
}

constexpr std::string_view WATER_HELP =
    "In sudden death the water rises after every turn, or only once all the teams still playing had one.";

}  // namespace

std::optional<SuddenDeathStep> sudden_death_step(std::string_view action) {
    if (!action.starts_with(STEP_ACTION)) {
        return std::nullopt;
    }

    const std::string_view named = action.substr(STEP_ACTION.size());
    const auto* const row = std::ranges::find_if(ROW_NAMES, [named](const auto& name) {
        return named.starts_with(name.first) && named.substr(name.first.size()).starts_with(':');
    });
    if (row == ROW_NAMES.end()) {
        return std::nullopt;
    }

    const std::string_view way = named.substr(row->first.size() + 1);
    if (way != "up" && way != "down") {
        return std::nullopt;
    }

    return SuddenDeathStep{.row = row->second, .way = way == "up" ? StepWay::UP : StepWay::DOWN};
}

SuddenDeathRule stepped(SuddenDeathRule rule, const SuddenDeathStep& step) {
    const std::int32_t by = step.way == StepWay::UP ? 1 : -1;
    switch (step.row) {
    case SuddenDeathRow::START: {
        constexpr auto COUNT = static_cast<std::int32_t>(sim::SUDDEN_DEATH_STARTS);
        rule.start = static_cast<SuddenDeathStart>((static_cast<std::int32_t>(rule.start) + by + COUNT) % COUNT);
        rule.turns = name_of(rule.start).turns;
        break;
    }
    case SuddenDeathRow::TURNS:
        if (counts_turns(rule)) {
            rule.turns = ((rule.turns - 1 + by + MOST_TURNS) % MOST_TURNS) + 1;
        }

        break;
    case SuddenDeathRow::WATER:
        rule.water_by_round = !rule.water_by_round;
        break;
    }

    return rule;
}

std::string sudden_death_text(const SuddenDeathRule& rule) {
    const StartName& start = name_of(rule.start);
    switch (rule.start) {
    case SuddenDeathStart::WORM_TURNS:
    case SuddenDeathStart::TEAM_TURNS:
        return std::format("{} turns a {}", rule.turns, start.each);
    case SuddenDeathStart::ROUND_TIME:
    case SuddenDeathStart::WORM_TIME:
    case SuddenDeathStart::SOFT_TIME:
    case SuddenDeathStart::STALEMATE:
        break;
    }

    return std::string(start.name);
}

rmlui::PageValues sudden_death_values(const SuddenDeathRule& rule) {
    const bool counts = counts_turns(rule);
    return {
        {"sudden_death_start", std::string(name_of(rule.start).name)},
        {"sudden_death_start_help", start_help(rule.start)},
        {"sudden_death_counts", counts},
        {"sudden_death_turns", counts ? turns_text(rule) : std::string()},
        {"sudden_death_turns_help", counts ? turns_help(rule) : std::string()},
        {"water_timing", std::string(water_text(rule))},
        {"water_timing_help", std::string(WATER_HELP)},
    };
}

rmlui::PageRows sudden_death_cards(const SuddenDeathRule& rule, std::string_view group) {
    const rmlui::PageValues values = sudden_death_values(rule);
    const auto text = [&values](const std::string& name) { return std::get<std::string>(values.at(name)); };
    const auto card = [&](std::string_view key, std::string_view title, const std::string& name) -> rmlui::PageFields {
        return {{"key", std::string(key)},
                {"group", std::string(group)},
                {"title", std::string(title)},
                {"help", text(std::format("{}_help", name))},
                {"value", text(name)}};
    };
    return {card("sudden-death-start", "Starts by", "sudden_death_start"),
            card("sudden-death-turns", "Turns needed", "sudden_death_turns"),
            card("water-timing", "Water timing", "water_timing")};
}

}  // namespace wh::app
