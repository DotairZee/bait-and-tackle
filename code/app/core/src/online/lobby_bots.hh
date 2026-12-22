// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <match/bot_teams.hh>

#include <wh/match_setup/online_request.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/wormnet/lobby/lobby_rows.hh>

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wh::app {

// The teams of a game the player hosts that the host gave the bot, each with
// how it plays it, by their names: a lobby holds one team of a name. Only the
// host's own teams can be the bot's. The lobby's messages have no word for
// it, so nothing of it goes to the other players but the lines tell() and
// tell_newcomer() give the host's chat, which name the teams.
class LobbyBots {
public:
    // The lobby's game is another one: no team is the bot's.
    void clear();
    // The teams in the lobby are `teams`, of the host `host`: a team gone,
    // or another player's, is not the bot's.
    void keep(std::span<const wormnet::LobbyTeamRow> teams, std::string_view host);

    // The team `name` given to the bot, at Medium and Balanced, or taken back.
    void step_player(std::string_view name);
    // The level the bot plays the team `name` at a step up or down, Easy to
    // Expert: whether it moved. A team that isn't the bot's has none.
    bool step_level(std::string_view name, match_setup::StepWay way);
    // What the bot's worms of the team `name` care about most a step on,
    // round at either end: whether it moved, as it does for a bot's team.
    bool step_personality(std::string_view name, match_setup::StepWay way);

    // How the bot plays the team `name`: none for one it doesn't.
    [[nodiscard]] std::optional<BotTeam> bot(std::string_view name) const;

    // What the host's chat says as the team `name` was given to the bot or
    // taken back, and to a player who just came in, as the lobby's chat box
    // takes them: an action, which starts with the host's nick. A newcomer
    // is told only while the bot has teams.
    [[nodiscard]] std::string tell(std::string_view name) const;
    [[nodiscard]] std::optional<std::string> tell_newcomer() const;

    // The bot's teams in a round started from `choices`, by their number in
    // the match, which counts the lobby's slots with a team in; `teams` are
    // the lobby's rows of them.
    [[nodiscard]] BotTeams round_teams(const match_setup::OnlineChoices& choices,
                                       std::span<const wormnet::LobbyTeamRow> teams) const;

private:
    std::map<std::string, BotTeam, std::less<>> bots_;
};

}  // namespace wh::app
