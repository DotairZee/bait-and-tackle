// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as an opponent in an offline match: on the turns of the teams
// Match setup gave it, the match reads the bot's keys in place of the
// player's.
#pragma once

#include <wh/bot/player.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>

#include <cstdint>
#include <memory>
#include <optional>

namespace wh::app {

class BotOpponent {
public:
    BotOpponent();
    ~BotOpponent();
    BotOpponent(const BotOpponent&) = delete;
    BotOpponent& operator=(const BotOpponent&) = delete;
    BotOpponent(BotOpponent&&) noexcept;
    BotOpponent& operator=(BotOpponent&&) noexcept;

    // The devices `match`, an offline match of `teams`, reads this frame:
    // the bot's on its teams' turns (those it plays when `computer` plays
    // the teams given the computer), else the player's own. While the
    // Escape menu shows, the player's: the match waits for it. A recording
    // or an online match is the player's alone.
    [[nodiscard]] controls::Devices& keys(game::Match& match, const game::MatchTeams& teams,
                                          game::ComputerPlayer computer, controls::Devices& own, std::uint64_t now_ms);
    // The match is gone: the bot stops thinking, and the next match starts
    // it again.
    void stop();

private:
    std::unique_ptr<bot::Player> player_;
    bool bot_turn_ = false;
};

// The bot's options for a match of `teams` when `computer` plays the teams
// given the computer: none when it plays none of them. A team's number in
// the match is its place in `teams`, from 1.
[[nodiscard]] std::optional<bot::PlayerOptions> bot_options(const game::MatchTeams& teams,
                                                            game::ComputerPlayer computer);

// The player's Escape, down or up, on `bot` too: on the bot's turns the
// player can still open the Escape menu. A press passed is taken on `own`
// (its latch, until it is let go), so the menu that opens, which reads
// `own`, doesn't take it again.
void pass_escape(controls::Devices& own, controls::Devices& bot);

}  // namespace wh::app
