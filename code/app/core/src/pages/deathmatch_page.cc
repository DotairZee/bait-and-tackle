// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/deathmatch_page.hh>

#include <wh/game/missions/deathmatch.hh>

#include <spdlog/spdlog.h>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace wh::app {

namespace {

constexpr std::string_view PLAY_ACTION = "deathmatch:play:";
constexpr std::string_view ROW_ID = "deathmatch-";

std::string play_action(std::size_t row) { return std::format("{}{}", PLAY_ACTION, row); }

std::string rank_name(std::span<const std::string> names, std::int8_t rank) {
    const std::size_t step = game::deathmatch_step(rank);
    return step < names.size() ? names[step] : std::string();
}

// The rank out of the top rank, and its name.
std::string rank_words(std::span<const std::string> names, std::int8_t rank) {
    const std::string name = rank_name(names, rank);
    const std::string number = std::format("Rank {} of {}", rank, game::TOP_DEATHMATCH_RANK);
    return name.empty() ? number : std::format("{}: {}", number, name);
}

std::uint32_t deathmatch_figure(const assets::Team& team, assets::TeamStatistic statistic) {
    return team.statistics.at(std::to_underlying(statistic)).deathmatch;
}

std::string record_words(const assets::Team& team) {
    const std::uint32_t won = deathmatch_figure(team, assets::TeamStatistic::GAMES_WON);
    const std::uint32_t lost = deathmatch_figure(team, assets::TeamStatistic::GAMES_LOST);
    const std::uint32_t kills = deathmatch_figure(team, assets::TeamStatistic::KILLS);
    if (won == 0 && lost == 0) {
        return "No deathmatch played yet.";
    }

    return std::format("Won {}, lost {}, with {} kill{}.", won, lost, kills, kills == 1 ? "" : "s");
}

std::string worms_words(std::int32_t worms) { return std::format("{} worm{}", worms, worms == 1 ? "" : "s"); }

// The match the team's rank calls for, in a sentence.
std::string next_words(const assets::Team& team) {
    const game::DeathmatchLineUp line_up = game::deathmatch_line_up(team.deathmatch_rank);
    std::string opponents;
    for (std::size_t place = 0; place < line_up.opponents.size(); ++place) {
        const game::DeathmatchOpponent& opponent = line_up.opponents[place];
        const std::string_view joint = place == 0 ? "" : place + 1 == line_up.opponents.size() ? " and " : ", ";
        opponents += std::format("{}level {} with {}", joint, opponent.cpu_level, worms_words(opponent.worms));
    }

    const std::size_t teams = line_up.opponents.size();
    return std::format("Next: {} against {} computer team{} on one side: {}.", worms_words(line_up.team_worms), teams,
                       teams == 1 ? "" : "s", opponents);
}

}  // namespace

rmlui::PageValues deathmatch_values(const DeathmatchShown& shown) {
    rmlui::PageRows rows;
    rows.reserve(shown.teams.size());
    for (std::size_t row = 0; row < shown.teams.size(); ++row) {
        const assets::Team& team = shown.teams[row].team;
        rows.push_back({{"title", assets::team_text(team.name)},
                        {"rank", rank_name(shown.rank_names, team.deathmatch_rank)},
                        {"number", std::format("{} of {}", team.deathmatch_rank, game::TOP_DEATHMATCH_RANK)},
                        {"action", play_action(row)}});
    }

    rmlui::PageValues values{
        {"rows", std::move(rows)},    {"listed", !shown.teams.empty()},
        {"no_game", !shown.has_game}, {"no_team", shown.has_game && shown.teams.empty()},
        {"lit", std::string()},
    };
    values.merge(deathmatch_card_values(shown, std::nullopt));
    return values;
}

rmlui::PageValues deathmatch_card_values(const DeathmatchShown& shown, std::optional<std::size_t> row) {
    if (!row || *row >= shown.teams.size()) {
        return {{"card", false},
                {"card_title", std::string()},
                {"card_rank", std::string()},
                {"card_record", std::string()},
                {"card_next", std::string()},
                {"card_action", std::string()}};
    }

    const assets::Team& team = shown.teams[*row].team;
    return {{"card", true},
            {"card_title", assets::team_text(team.name)},
            {"card_rank", rank_words(shown.rank_names, team.deathmatch_rank)},
            {"card_record", record_words(team)},
            {"card_next", next_words(team)},
            {"card_action", play_action(*row)}};
}

std::string deathmatch_row_id(std::size_t row) { return std::format("{}{}", ROW_ID, row); }

std::expected<void, std::string> add_deathmatch_model(rmlui::UI& ui) {
    return ui.add_model(DEATHMATCH_MODEL, deathmatch_values({}));
}

void show_deathmatch(rmlui::UI& ui, const DeathmatchShown& shown, std::optional<std::size_t> row) {
    rmlui::PageValues values = deathmatch_values(shown);
    for (auto& [name, value] : deathmatch_card_values(shown, row)) {
        values.insert_or_assign(name, std::move(value));
    }

    for (const auto& [name, value] : values) {
        if (const auto set = ui.set_value(DEATHMATCH_MODEL, name, value); !set) {
            spdlog::error("the Deathmatch page can't show {}: {}", name, set.error());
        }
    }
}

void show_deathmatch_card(rmlui::UI& ui, const DeathmatchShown& shown, std::size_t row) {
    for (const auto& [name, value] : deathmatch_card_values(shown, row)) {
        if (const auto set = ui.set_value(DEATHMATCH_MODEL, name, value); !set) {
            spdlog::error("the Deathmatch card can't show {}: {}", name, set.error());
        }
    }
}

Toast::Words deathmatch_result_words(std::string_view team, const game::DeathmatchCounted& counted,
                                     std::span<const std::string> rank_names) {
    std::string_view heading = "Deathmatch lost";
    if (counted.outcome == game::DeathmatchOutcome::WON) {
        heading = "Deathmatch won";
    } else if (counted.outcome == game::DeathmatchOutcome::QUIT) {
        heading = "Deathmatch left";
    }

    std::string reason = std::format("{}.", rank_words(rank_names, counted.rank));
    if (counted.rank > counted.rank_before) {
        reason += std::format(" Up from {}.", counted.rank_before);
    } else if (counted.rank < counted.rank_before) {
        reason += std::format(" Down from {}.", counted.rank_before);
    }

    if (counted.unlocked) {
        reason += " Unlocked the God Worms option.";
    }

    return {.heading = std::string(heading), .name = std::string(team), .reason = std::move(reason)};
}

std::optional<std::size_t> deathmatch_chosen(std::string_view action) {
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
