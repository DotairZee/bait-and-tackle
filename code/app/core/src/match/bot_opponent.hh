// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as an opponent in an offline match: on the turns of the teams
// Match setup gave it, the match reads the bot's keys in place of the
// player's.
#pragma once

#include <wh/bot/player.hh>
#include <wh/controls/actions/binding_set.hh>
#include <wh/controls/commands/match_input.hh>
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
    // the bot's on the turns of the teams it plays, else the player's own. While the
    // Escape menu shows, the player's: the match waits for it. A recording
    // or an online match is the player's alone. On the bot's turns the
    // player's pointer looks around (game::Match::look_around): it pans
    // the camera, and its second button shows the weapons of the player's
    // team that played last, or else of the first team the bot doesn't
    // play. The bot's hands press WA's own keys (the arrows walk and aim,
    // Enter jumps, Space fires), so on its turns the match reads them with
    // WA's bindings (controls::default_bindings), whatever the player bound,
    // and with the player's again as soon as it reads the player's keys.
    [[nodiscard]] controls::Devices& keys(game::Match& match, const game::MatchTeams& teams, controls::Devices& own,
                                          std::uint64_t now_ms);
    // The match is gone: the bot stops thinking, and the next match starts
    // it again.
    void stop();

private:
    // The team whose weapons the player's look around shows: the player's
    // that played last, else the first the bot doesn't play; 0 for none.
    [[nodiscard]] std::uint32_t looked_at(const game::MatchTeams& teams) const;

    // The match reads the bot's keys with WA's own bindings, or the
    // player's again (see keys()).
    void read_bot_keys(controls::MatchInput& input, bool bots);

    std::unique_ptr<bot::Player> player_;
    // The player's bindings, kept while the match reads the bot's keys with
    // WA's own.
    std::optional<controls::BindingSet> players_bindings_;
    bool bot_turn_ = false;
    // The player's team that played last, by its number in the match; 0
    // before one has.
    std::uint32_t own_team_ = 0;
};

// The bot's options for a match of `teams`: none when it plays none of
// them. A team's number in the match is its place in `teams`, from 1.
[[nodiscard]] std::optional<bot::PlayerOptions> bot_options(const game::MatchTeams& teams);

// The player's Escape, down or up, on `bot` too: on the bot's turns the
// player can still open the Escape menu. A press passed is taken on `own`
// (its latch, until it is let go), so the menu that opens, which reads
// `own`, doesn't take it again.
void pass_escape(controls::Devices& own, controls::Devices& bot);

}  // namespace wh::app
