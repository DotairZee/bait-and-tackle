// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/bot/player.hh>
#include <wh/game/match/bot_rules.hh>
#include <wh/game/match/match_teams.hh>

#include <array>
#include <optional>

namespace wh::app {

// How the bot plays a team.
struct BotTeam {
    game::BotLevel level = game::BotLevel::MEDIUM;
    game::BotPersonality personality = game::BotPersonality::BALANCED;
    // The community scheme's rules it keeps to: the same for all of them.
    game::BotRules rules = game::BotRules::NONE;

    bool operator==(const BotTeam&) const = default;
};

// The teams of a match the bot plays, by their number in the match less one:
// none for a team it doesn't play.
using BotTeams = std::array<std::optional<BotTeam>, bot::MOST_TEAMS>;

}  // namespace wh::app
