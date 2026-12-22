// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/assets/game_files/team.hh>
#include <wh/game/match/bot_rules.hh>
#include <wh/ids/teams.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/quick_options.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace wh::game {

// The teams' colours, which are their alliances: WA's red, blue, green, yellow,
// magenta and cyan, and a Bait & Tackle match's orange, teal, brown and violet.
inline constexpr auto TEAM_COLOURS = static_cast<std::int8_t>(ids::TEAM_COLOURS);
inline constexpr auto WA_TEAM_COLOURS = static_cast<std::int8_t>(ids::WA_TEAM_COLOURS);
inline constexpr auto MOST_WORMS = static_cast<std::int8_t>(ids::TEAM_WORMS);

// How lethal the app's bot plays a team (wh::bot::Difficulty): its worms go
// for damage and miss often, go for damage and miss now and then, go for the
// kill and miss only hard shots, or go for the kill and never miss.
enum class BotLevel : std::uint8_t {
    EASY,
    MEDIUM,
    HARD,
    EXPERT
};

// What the worms of a team the app's bot plays care about most
// (wh::bot::Personality).
enum class BotPersonality : std::uint8_t {
    BALANCED,
    RECKLESS,
    TACTICAL,
    VENGEFUL,
    KNOCK_OFF_ARTIST
};

// A team's handicap takes a quarter of its worms' energy off, or adds it.
inline constexpr std::int8_t LEAST_HANDICAP = -1;
inline constexpr std::int8_t MOST_HANDICAP = 1;

// Who plays a team the player gives the computer in Match setup, chosen
// team by team: WA's own computer, as WA.exe plays a computer team, or the
// app's bot. WA's makes it a computer team in the match and its recording;
// the bot presses a player's keys for it.
enum class ComputerPlayer : std::uint8_t {
    WA,
    BAIT_AND_TACKLE
};

// WA's computer's levels, as its team editor sets them: 1 to 5. A team the
// player gives it starts in the middle.
inline constexpr std::int8_t LEAST_CPU_LEVEL = 1;
inline constexpr std::int8_t MOST_CPU_LEVEL = 5;
inline constexpr std::int8_t FIRST_CPU_LEVEL = 3;

// Whether `team` is a computer team, one WA's lobby takes as a computer
// player (Team::lobby_player below zero). WA's computer plays it, at the
// level saved with it.
[[nodiscard]] bool computer_team(const assets::Team& team);

// The teams Match setup puts in the match, from the saved teams, as WA's
// lobby holds them: ten at most, each saved team once, and no computer team.
// WA's Deathmatch screen puts its own computer teams beside the player's
// (put).
class MatchTeams {
public:
    [[nodiscard]] std::span<const match_setup::LiveTeam> teams() const { return teams_; }

    [[nodiscard]] bool full() const { return teams_.size() >= match_setup::LIVE_TEAM_SLOTS; }

    // Whether the match is past what WA can play: more than six teams, or one
    // of a colour WA has not. Such a match is a Bait & Tackle match.
    [[nodiscard]] bool past_wa() const;

    // Whether the saved team at `store_index` is in.
    [[nodiscard]] bool has(std::int8_t store_index) const;

    // The saved team at `store_index` goes in last, as WA's lobby adds one: in
    // the first colour no team has, with three worms and no handicap. False
    // when the match is full or the team is in already.
    bool add(const assets::Team& team, std::int8_t store_index);
    // `team` goes in last as it is, its alliance, worms and handicap kept, as
    // WA's Deathmatch screen puts its teams in: the player's saved team and
    // computer teams of its own. False when the match is full.
    bool put(const match_setup::LiveTeam& team);
    void remove(std::size_t team);
    // The saved team at `store_index`, saved again as `team`: the match's copy
    // of it, if it is in, takes its names and the rest, and keeps its
    // colour, worms and handicap.
    void saved_again(std::int8_t store_index, const assets::Team& team);

    // The team's colour and handicap go round at either end, as the lobby's
    // buttons do; its worms stop at 1 and at 8.
    // The colours past WA's six are there in a match that is Bait & Tackle's
    // (`bt`) or that its teams make so (past_wa).
    void step_colour(std::size_t team, match_setup::StepWay way, bool bt);
    void step_worms(std::size_t team, match_setup::StepWay way);
    void step_handicap(std::size_t team, match_setup::StepWay way);

    // Whether the computer plays the team: a saved computer team, or one
    // the player gave it. A team goes in played by the player, but a saved
    // computer team.
    [[nodiscard]] bool played_by_computer(std::size_t team) const;
    // Whether the team is a saved computer team, which WA's computer always
    // plays, at its saved level.
    [[nodiscard]] bool saved_computer(std::size_t team) const;
    // Which computer plays the team; none for the player's team.
    [[nodiscard]] std::optional<ComputerPlayer> played_by(std::size_t team) const;
    // Whether the app's bot plays the team, pressing the keys for it on its
    // turns. The match itself never hears of it: to the match and its
    // recording the team is a player's as any other.
    [[nodiscard]] bool played_by_bot(std::size_t team) const;
    // Who plays the team steps round the player, the bot and WA's computer,
    // up in that order. A team given the computer starts at Medium and
    // Balanced for the bot and level 3 for WA's, and keeps the levels chosen while a
    // computer plays it. A saved computer team stays WA's.
    void step_player(std::size_t team, match_setup::StepWay way);
    // How lethal the bot plays the team: Medium for a team the player plays.
    [[nodiscard]] BotLevel bot_level(std::size_t team) const;
    // Easy, Medium, Hard and Expert, without going round.
    void step_bot_level(std::size_t team, match_setup::StepWay way);
    // What the bot's worms of the team care about most: Balanced for a team
    // the player plays.
    [[nodiscard]] BotPersonality bot_personality(std::size_t team) const;
    // Round at either end.
    void step_bot_personality(std::size_t team, match_setup::StepWay way);

    // The community scheme's rules every team the bot plays keeps to: none
    // until the player chooses some.
    [[nodiscard]] BotRules bot_rules() const { return bot_rules_; }

    // Round at either end.
    void step_bot_rules(match_setup::StepWay way);
    // The level WA's computer plays the team on: a saved computer team's
    // own, or the one the player chose; 3 for a team the player plays.
    [[nodiscard]] std::int8_t cpu_level(std::size_t team) const;
    // 1 to 5, without going round; a saved computer team's stays.
    void step_cpu_level(std::size_t team, match_setup::StepWay way);

    // The teams as the match takes them: each one WA's computer plays is a
    // computer team at its level.
    [[nodiscard]] std::vector<match_setup::LiveTeam> live_teams() const;

    bool operator==(const MatchTeams&) const = default;

private:
    // Which computer the player gave a team, and the levels they chose for
    // it.
    struct Computer {
        ComputerPlayer player = ComputerPlayer::BAIT_AND_TACKLE;
        BotLevel bot = BotLevel::MEDIUM;
        BotPersonality personality = BotPersonality::BALANCED;
        std::int8_t cpu_level = FIRST_CPU_LEVEL;

        bool operator==(const Computer&) const = default;
    };

    std::vector<match_setup::LiveTeam> teams_;
    // One for each of teams_, in its order: the computer the player gave the
    // team and its levels, if they gave it one.
    std::vector<std::optional<Computer>> computers_;
    BotRules bot_rules_ = BotRules::NONE;
};

// The teams saved in a game folder, and whether one of them can be saved
// back (TeamStore): not while the file holds bytes the game itself drops as
// it saves.
struct SavedTeams {
    std::vector<assets::Team> teams;
    bool can_save = true;
    // Whether the file is there (TeamStore::found).
    bool found = true;
};

// The teams saved in `game_folder`'s User\Teams\WG.WGT, in its order, as
// TeamStore::read reads them: none when there is no such file, and why for
// one WA can't read.
[[nodiscard]] std::expected<SavedTeams, std::string> read_saved_teams(const std::filesystem::path& game_folder);

}  // namespace wh::game
