// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/match_setup_page.hh>

#include <match/match_rounds.hh>
#include <pages/match_map_page.hh>
#include <pages/round_banner.hh>
#include <pages/scheme_texts.hh>
#include <pages/scheme_window_page.hh>
#include <pages/sections_page.hh>
#include <pages/team_steps.hh>
#include <pages/team_texts.hh>
#include <pages/vehicle_rows.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/bot_rules.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/utils/windows_1252.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wh::app {

namespace {

using match_setup::QuickOption;

constexpr std::string_view SCHEME_ACTION = "scheme:";
constexpr std::string_view PICK = "pick";
constexpr std::string_view ABOUT = "about";
// Where a key goes by RmlUi's own search.
constexpr std::string_view AUTO_NAVIGATION = "auto";
// The pages' class while a team is open.
constexpr std::string_view TEAM_OPEN_CLASS = "team-open";
// Who plays a team: the player at the machine, the app's bot, which
// presses the keys for it on its turns, or WA's computer.
constexpr std::string_view OWN_PLAYER = "You";
constexpr std::string_view BOT_PLAYER = "B&T bot";
constexpr std::string_view WA_PLAYER = "WA's computer";
constexpr std::string_view BOT_LINE = " · the B&T bot plays on ";
constexpr std::string_view WA_LINE = " · WA's computer plays on level ";
// How lethal the bot plays a team, by game::BotLevel.
constexpr std::array<std::string_view, 4> BOT_LEVELS{"Easy", "Medium", "Hard", "Expert"};
// What its worms care about most, by game::BotPersonality.
constexpr std::array<std::string_view, 5> BOT_PERSONALITIES{"Balanced", "Reckless", "Tactical", "Vengeful",
                                                            "Knock-off artist"};

// The community schemes whose rules the bot's teams can keep to, by
// game::BotRules, and what the footer says of each: what the bot does, and
// which part of the rules it leaves out.
constexpr std::array<std::string_view, 5> BOT_RULES{"None", "Shopper", "Roper", "Fort", "BnG"};
constexpr std::array<std::string_view, 5> BOT_RULES_HELP{
    "A community scheme's rules every B&T bot team keeps to. The game enforces none, and the bot plays each set only "
    "partly: step to one to read how.",
    "Weapon crate, then attack, from the rope where that can be; with three teams, hurt the healthiest. Played partly: "
    "no walls to touch, no pile exception.",
    "Health crate, then attack, from the rope where that can be. Played partly: with no crate in reach the bot moves "
    "and doesn't touch both walls instead.",
    "The bot's worms keep to their own half of the map. Played partly: they build no fort.",
    "Own half, no straight bazooka, sitters or close teleports, grenades of 2 to 4 seconds. Played partly: the bot may "
    "hide where no grenade gets."};

constexpr std::string_view WINDOW_ACTION = "match:window:";

// How the title line names a window, and its name in the action that
// shows it.
struct WindowName {
    SetupWindow window;
    std::string_view title;
    std::string_view key;
};

constexpr std::array WINDOW_NAMES{
    WindowName{.window = SetupWindow::MAP, .title = "MAP", .key = "map"},
    WindowName{.window = SetupWindow::SCHEME, .title = "SCHEME", .key = "scheme"},
    WindowName{.window = SetupWindow::TEAMS, .title = "TEAMS", .key = "teams"},
};

// A quick option by its name in the stepper's actions.
struct QuickRow {
    QuickOption option;
    std::string_view action;
};

constexpr std::array<QuickRow, 6> QUICK_ROWS{{
    {.option = QuickOption::TURN_TIME, .action = "turn-time"},
    {.option = QuickOption::ROUND_TIME, .action = "round-time"},
    {.option = QuickOption::WINS, .action = "wins"},
    {.option = QuickOption::WORM_SELECT, .action = "worm-select"},
    {.option = QuickOption::WORM_ENERGY, .action = "worm-energy"},
    {.option = QuickOption::PLACING_WORMS, .action = "placing-worms"},
}};

// The match's teams as the banner reads them, with their wins: none for a
// team past the wins counted.
std::vector<RoundTeam> round_teams(const game::MatchTeams& teams, const MatchRounds& rounds) {
    std::vector<RoundTeam> rows;
    const auto in = teams.teams();
    rows.reserve(in.size());
    for (std::size_t row = 0; row < in.size(); ++row) {
        rows.push_back({.name = team_name(in[row].team),
                        .owner = {},
                        .colour = in[row].alliance,
                        .wins = row < rounds.wins.size() ? rounds.wins[row] : 0});
    }

    return rows;
}

// The big button's words and what it asks: the next round's start, or once
// the match is over back to Match setup.
struct StartButton {
    std::string text;
    std::string hint;
    std::string help;
    std::string_view action;
};

StartButton start_button(const MatchRounds* rounds) {
    if (rounds == nullptr) {
        return {.text = "START THE GAME",
                .hint = "Start the game",
                .help = "The match starts with these teams, on this map, by this scheme.",
                .action = START_MATCH_ACTION};
    }

    if (rounds->played.match_over) {
        return {.text = "BACK TO MATCH SETUP",
                .hint = {},
                .help = "Every team's wins are cleared, and Match setup opens for the next match.",
                .action = END_MATCH_ACTION};
    }

    const std::int32_t next = rounds->played.count + 1;
    return {.text = std::format("START ROUND {}", next),
            .hint = std::format("Start round {}", next),
            .help = std::format("Round {} starts with these teams, on this map, by this scheme.", next),
            .action = START_MATCH_ACTION};
}

// Every value of the page that follows the scheme.
rmlui::PageValues every_scheme_value(const game::MatchScheme& scheme) {
    rmlui::PageValues values = scheme_values(scheme);
    values.merge(scheme_file_values(scheme));
    values.merge(rules_guess_values(scheme));
    return values;
}

// Whether the window of the vehicles is over the page.
constexpr std::string_view VEHICLES_WINDOW = "vehicles_window";

}  // namespace

rmlui::PageValues rules_guess_values(const game::MatchScheme& scheme) {
    const std::optional<game::BotRules> like = game::bot_rules_like(scheme);
    return {{"rules_guess",
             like ? std::format("Looks like {}", BOT_RULES.at(static_cast<std::size_t>(*like))) : std::string()}};
}

std::expected<void, std::string> add_match_setup_model(rmlui::UI& ui, const game::MatchScheme& scheme) {
    rmlui::PageValues values = every_scheme_value(scheme);
    values.merge(scheme_window_values(std::nullopt));
    values.merge(match_teams_values(game::MatchTeams(), std::nullopt));
    values.merge(setup_rounds_values(nullptr, game::MatchTeams()));
    values.merge(match_map_values(nullptr));
    values.merge(map_kind_values(game::seeded_map(0), 0));
    values.merge(vehicle_values({}));
    values.emplace(VEHICLES_WINDOW, false);
    values.emplace(ABOUT, std::string());
    return ui.add_model(MATCH_SETUP_MODEL, values);
}

void show_match_setup(rmlui::UI& ui, const game::MatchScheme& scheme) {
    for (const auto& [name, value] : every_scheme_value(scheme)) {
        if (const auto set = ui.set_value(MATCH_SETUP_MODEL, name, value); !set) {
            spdlog::error("Match setup can't show {}: {}", name, set.error());
        }
    }
}

void show_vehicles(rmlui::UI& ui, const sim::VehicleSetup& setup, bool window) {
    rmlui::PageValues values = vehicle_values(setup);
    values.emplace(VEHICLES_WINDOW, window);
    for (const auto& [name, value] : values) {
        if (const auto set = ui.set_value(MATCH_SETUP_MODEL, name, value); !set) {
            spdlog::error("Match setup can't show {}: {}", name, set.error());
        }
    }
}

rmlui::PageValues setup_window_sections(SetupWindow window) {
    rmlui::PageRows rows;
    for (const WindowName& named : WINDOW_NAMES) {
        rows.push_back({{"title", std::string(named.title)},
                        {"action", std::format("{}{}", WINDOW_ACTION, named.key)},
                        {"shown", named.window == window}});
    }

    return {{"sections", std::move(rows)}, {"has_sections", true}};
}

void show_setup_windows(rmlui::UI& ui, SetupWindow window) {
    for (const auto& [name, value] : setup_window_sections(window)) {
        if (const auto set = ui.set_value(SECTIONS_MODEL, name, value); !set) {
            spdlog::error("the title line can't show Match setup's {}: {}", name, set.error());
        }
    }
}

std::optional<SetupWindow> setup_window_chosen(std::string_view action) {
    if (!action.starts_with(WINDOW_ACTION)) {
        return std::nullopt;
    }

    const auto named = std::ranges::find(WINDOW_NAMES, action.substr(WINDOW_ACTION.size()), &WindowName::key);
    if (named == WINDOW_NAMES.end()) {
        return std::nullopt;
    }

    return named->window;
}

std::optional<SchemeStep> scheme_step(std::string_view action) {
    if (!action.starts_with(SCHEME_ACTION)) {
        return std::nullopt;
    }

    const std::string_view named = action.substr(SCHEME_ACTION.size());
    const std::size_t colon = named.find(':');
    if (colon == std::string_view::npos) {
        return std::nullopt;
    }

    const std::optional<match_setup::StepWay> way = step_way(named.substr(colon + 1));
    if (!way) {
        return std::nullopt;
    }

    const std::string_view which = named.substr(0, colon);
    if (which == PICK) {
        return SchemeStep{.option = std::nullopt, .way = *way};
    }

    const auto row = std::ranges::find(QUICK_ROWS, which, &QuickRow::action);
    if (row == QUICK_ROWS.end()) {
        return std::nullopt;
    }

    return SchemeStep{.option = row->option, .way = *way};
}

std::string name_text(const assets::TeamName& name) {
    // Up to its terminator, and no further than the most it holds.
    const auto held = std::span(name).first(assets::TEAM_NAME_SIZE - 1);
    const auto end = std::ranges::find(held, std::uint8_t{0});
    return utils::utf8_from_windows_1252(std::span<const std::uint8_t>(held.begin(), end));
}

std::string team_name(const assets::Team& team) { return name_text(team.name); }

namespace {

// The end of a row's line for who plays its team: " · the B&T bot plays on
// Medium", " · the B&T bot plays on Hard, Reckless", " · WA's computer plays on level 3", or nothing for the player.
std::string computer_line(const game::MatchTeams& teams, std::size_t team) {
    const std::optional<game::ComputerPlayer> player = teams.played_by(team);
    if (player == game::ComputerPlayer::WA) {
        return std::format("{}{}", WA_LINE, teams.cpu_level(team));
    }

    if (player == game::ComputerPlayer::BAIT_AND_TACKLE) {
        // Its personality goes after the level, unless it is Balanced.
        const game::BotPersonality personality = teams.bot_personality(team);
        const std::string line =
            std::format("{}{}", BOT_LINE, BOT_LEVELS.at(static_cast<std::size_t>(teams.bot_level(team))));
        return personality == game::BotPersonality::BALANCED
                   ? line
                   : std::format("{}, {}", line, BOT_PERSONALITIES.at(static_cast<std::size_t>(personality)));
    }

    return {};
}

}  // namespace

std::string team_row_id(std::size_t team) { return std::format("{}{}", TEAM_ROW_ID, team); }

rmlui::PageValues match_teams_values(const game::MatchTeams& teams, std::optional<std::size_t> open,
                                     const MatchRounds* rounds) {
    const auto in = teams.teams();
    // The open team's place, read once as a plain number: GCC 16 takes later
    // reads of the optional, past the calls between, for ones that may be
    // uninitialised.
    const std::size_t place = open.value_or(in.size());
    const bool shown = rounds == nullptr && place < in.size();

    const std::vector<RoundTeam> round_rows =
        rounds != nullptr ? round_teams(teams, *rounds) : std::vector<RoundTeam>();

    // Down from the list's last control, a row or Add a team, goes to the
    // open team's steppers.
    // The search can't reach them from a list that scrolls.
    const std::string past_rows = shown ? std::format("#{}", OPEN_TEAM_ID) : std::string(AUTO_NAVIGATION);
    rmlui::PageRows rows;
    for (std::size_t row = 0; row < in.size(); ++row) {
        const match_setup::LiveTeam& team = in[row];
        const bool last = row + 1 == in.size() && teams.full();
        rmlui::PageFields fields{{"name", team_name(team.team)},
                                 {"line", std::format("{} · {}{}", worms_text(team.worm_count),
                                                      handicap_line(team.handicap), computer_line(teams, row))},
                                 {"colour", std::format("team-{}", team.alliance)},
                                 {"action", rounds != nullptr ? std::string() : team_open_action(row)},
                                 {"open", shown && place == row},
                                 {"down", last ? past_rows : std::string(AUTO_NAVIGATION)}};
        fields.merge(
            team_wins(rounds != nullptr ? &rounds->played : nullptr, rounds != nullptr ? &round_rows[row] : nullptr));
        rows.push_back(std::move(fields));
    }

    rmlui::PageValues values{
        {"teams", std::move(rows)},
        {"team_note", rounds != nullptr ? wins_note(rounds->played.needed)
                                        : std::format("{} of {}", in.size(), match_setup::LIVE_TEAM_SLOTS)},
        {"no_teams", in.empty()},
        {"bot_note", std::ranges::any_of(std::views::iota(std::size_t{0}, in.size()),
                                         [&teams](std::size_t team) { return teams.played_by_bot(team); })},
        {"bot_rules", std::string(BOT_RULES.at(static_cast<std::size_t>(teams.bot_rules())))},
        {"rules_help", std::string(BOT_RULES_HELP.at(static_cast<std::size_t>(teams.bot_rules())))},
        {"past_wa", teams.past_wa()},
        {"can_add", !teams.full()},
        {"team_open", shown},
        {"add_down", past_rows},
        {"open_row", std::string(AUTO_NAVIGATION)},
        {"open_name", std::string()},
        {"open_colour", std::string()},
        {"open_worms", std::string()},
        {"fewest_worms", false},
        {"most_worms", false},
        {"open_handicap", std::string()},
        {"open_player", std::string()},
        {"open_bot", false},
        {"open_wa", false},
        {"open_difficulty", std::string()},
        {"open_personality", std::string()},
        {"easiest_level", false},
        {"hardest_level", false},
    };
    if (shown) {
        const match_setup::LiveTeam& team = in[place];
        values["open_row"] = std::format("#{}", team_row_id(place));
        values["open_name"] = team_name(team.team);
        values["open_colour"] = std::string(colour_name(team.alliance));
        values["open_worms"] = std::to_string(team.worm_count);
        values["fewest_worms"] = team.worm_count <= 1;
        values["most_worms"] = team.worm_count >= game::MOST_WORMS;
        values["open_handicap"] = std::string(handicap_text(team.handicap));
        const std::optional<game::ComputerPlayer> player = teams.played_by(place);
        values["open_bot"] = player.has_value();
        values["open_wa"] = player == game::ComputerPlayer::WA;
        if (player == game::ComputerPlayer::WA) {
            // A saved computer team's level is its own: neither way steps it.
            const std::int8_t level = teams.cpu_level(place);
            const bool fixed = teams.saved_computer(place);
            values["open_player"] = std::string(WA_PLAYER);
            values["open_difficulty"] = std::to_string(level);
            values["easiest_level"] = fixed || level <= game::LEAST_CPU_LEVEL;
            values["hardest_level"] = fixed || level >= game::MOST_CPU_LEVEL;
        } else {
            const game::BotLevel level = teams.bot_level(place);
            values["open_player"] = std::string(player ? BOT_PLAYER : OWN_PLAYER);
            values["open_difficulty"] = std::string(BOT_LEVELS.at(static_cast<std::size_t>(level)));
            values["easiest_level"] = level == game::BotLevel::EASY;
            values["hardest_level"] = level == game::BotLevel::EXPERT;
            values["open_personality"] =
                std::string(BOT_PERSONALITIES.at(static_cast<std::size_t>(teams.bot_personality(place))));
        }
    }

    return values;
}

void show_match_teams(rmlui::UI& ui, const game::MatchTeams& teams, std::optional<std::size_t> open,
                      const MatchRounds* rounds) {
    ui.set_page_class(TEAM_OPEN_CLASS, rounds == nullptr && open.has_value() && *open < teams.teams().size());
    for (const auto& [name, value] : match_teams_values(teams, open, rounds)) {
        if (const auto set = ui.set_value(MATCH_SETUP_MODEL, name, value); !set) {
            spdlog::error("Match setup can't show {}: {}", name, set.error());
        }
    }
}

rmlui::PageValues setup_rounds_values(const MatchRounds* rounds, const game::MatchTeams& teams) {
    StartButton start = start_button(rounds);
    rmlui::PageValues values{{"between", rounds != nullptr},
                             {"match_over", rounds != nullptr && rounds->played.match_over},
                             {"start_text", std::move(start.text)},
                             {"start_hint", std::move(start.hint)},
                             {"start_help", std::move(start.help)},
                             {"start_action", std::string(start.action)},
                             {"start_long", rounds != nullptr && rounds->played.match_over}};
    if (rounds == nullptr) {
        values.merge(rmlui::PageValues{{"title", std::string("Match setup")},
                                       {"banner_title", std::string()},
                                       {"banner_line", std::string()},
                                       {"banner_score", std::string()},
                                       {"banner_score_note", std::string()},
                                       {"banner_colour", std::string()},
                                       {"banner_won", false},
                                       {"match_note", std::string()},
                                       {"lock_line", std::string()}});
        return values;
    }

    values.emplace("lock_line", rounds->played.match_over
                                    ? std::string("Teams, scheme and map open again for the next match.")
                                    : std::string("Teams, scheme and map stay as they are until the match is over."));
    values.merge(banner_values(rounds->played, round_teams(teams, *rounds)));
    return values;
}

void show_match_rounds(rmlui::UI& ui, const MatchRounds* rounds, const game::MatchTeams& teams) {
    for (const auto& [name, value] : setup_rounds_values(rounds, teams)) {
        if (const auto set = ui.set_value(MATCH_SETUP_MODEL, name, value); !set) {
            spdlog::error("Match setup can't show {}: {}", name, set.error());
        }
    }
}

}  // namespace wh::app
