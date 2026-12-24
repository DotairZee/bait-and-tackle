// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as an opponent: on the turns of the teams Match setup gave it, or
// the lobby of a game the player hosts, the match reads the bot's keys in
// place of the player's.
#pragma once

#include <match/bot_teams.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/player.hh>
#include <wh/controls/actions/binding_set.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/sim/state/match_state.hh>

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

    // The devices `match`, whose teams `teams` the bot plays, reads this
    // frame: the bot's on the turns of those, else the player's own. While
    // the Escape menu shows, the player's: an offline match waits for it,
    // and an online match's turn goes on without the bot's keys. A recording
    // is the player's alone. In an online match the bot plays only on the
    // host's machine, and only the host's own teams: its keys make the
    // host's commands, which go out to the other players as any of the
    // host's do, so their machines see a player's team. On the bot's turns the
    // player's pointer looks around (game::Match::look_around): it pans
    // the camera, and its second button shows the weapons of the player's
    // team that played last, or else of the first team the bot doesn't
    // play. The bot's hands press WA's own keys (the arrows walk and aim,
    // Enter jumps, Space fires), so on its turns the match reads them with
    // WA's bindings (controls::default_bindings), whatever the player bound,
    // and with the player's again as soon as it reads the player's keys.
    [[nodiscard]] controls::Devices& keys(game::Match& match, const BotTeams& teams, controls::Devices& own,
                                          std::uint64_t now_ms);
    // The match is gone: the bot stops thinking, and the next match starts
    // it again.
    void stop();

private:
    // The team whose weapons the player's look around shows: the player's
    // that played last, else the first of the player's the bot doesn't play;
    // 0 for none. In an online match never another player's.
    [[nodiscard]] std::uint32_t looked_at(const game::Match& match, const BotTeams& teams) const;

    // The match reads the bot's keys with WA's own bindings, or the
    // player's again (see keys()).
    void read_bot_keys(controls::MatchInput& input, bool bots);

    // As a turn of a team the bot plays starts, in a match with crafting on,
    // that team's orders to its bench (bot::craft_choice). True while the
    // player waits for what they bring: where a weapon made comes at once, it
    // thinks its turn through with that weapon in hand.
    [[nodiscard]] bool use_bench(game::Match& match, const bot::Turn& turn, std::uint64_t now_ms);

    std::unique_ptr<bot::Player> player_;
    // The player's bindings, kept while the match reads the bot's keys with
    // WA's own.
    std::optional<controls::BindingSet> players_bindings_;
    bool bot_turn_ = false;
    // The team and worm whose turn the bench was last used for, the orders it
    // may still get in that turn, the number of the one it hasn't taken yet,
    // and when the player waits for that no longer.
    bot::Turn crafted_for_;
    std::int32_t orders_left_ = 0;
    std::optional<std::int32_t> order_given_;
    std::uint64_t bench_until_ms_ = 0;
    // Each team's level and personality, as the bot's options have them.
    bot::PlayerOptions options_;
    // The player's team that played last, by its number in the match; 0
    // before one has.
    std::uint32_t own_team_ = 0;
};

// The teams of an offline match the bot plays. A team's number in the match
// is its place in `teams`, from 1.
[[nodiscard]] BotTeams bot_teams(const game::MatchTeams& teams);

// Those of `teams` the bot may play in an online match this machine plays,
// whose state is `state`: the host's own teams on the host's machine, and
// none on another player's.
[[nodiscard]] BotTeams hosts_bot_teams(const BotTeams& teams, const sim::MatchState& state);

// The bot's options for a match whose teams `teams` it plays: none when it
// plays none.
[[nodiscard]] std::optional<bot::PlayerOptions> bot_options(const BotTeams& teams);

// The player's Escape, down or up, on `bot` too: on the bot's turns the
// player can still open the Escape menu. A press passed is taken on `own`
// (its latch, until it is let go), so the menu that opens, which reads
// `own`, doesn't take it again.
void pass_escape(controls::Devices& own, controls::Devices& bot);

}  // namespace wh::app
