// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as an opponent in an offline match.
#include <match/bot_opponent.hh>

#include <wh/bot/player.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/devices/latch.hh>
#include <wh/controls/events/input_event.hh>
#include <wh/controls/events/key.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace wh::app {

BotOpponent::BotOpponent() = default;

BotOpponent::~BotOpponent() = default;

BotOpponent::BotOpponent(BotOpponent&&) noexcept = default;

BotOpponent& BotOpponent::operator=(BotOpponent&&) noexcept = default;

controls::Devices& BotOpponent::keys(game::Match& match, const game::MatchTeams& teams, game::ComputerPlayer computer,
                                     controls::Devices& own, std::uint64_t now_ms) {
    controls::MatchInput* input = match.input();
    if (input == nullptr || match.online() || match.escape_menu() != game::EscapeMenuShown::NONE) {
        return own;
    }

    if (!player_) {
        const std::optional<bot::PlayerOptions> options = bot_options(teams, computer);
        if (!options) {
            return own;
        }

        player_ = std::make_unique<bot::Player>(*options);
    }

    controls::Devices& bot = player_->devices();
    bot.set_window(own.window());
    const bool turn = player_->act({.state = match.state(),
                                    .input = *input,
                                    .devices = bot,
                                    .now_ms = now_ms,
                                    .timing = match.timing_phase(),
                                    .online = false},
                                   *input);
    // What the player pressed while the bot played is not theirs to play.
    if (!turn && bot_turn_) {
        own.resync_keyboard();
    }

    bot_turn_ = turn;
    if (!turn) {
        return own;
    }

    pass_escape(own, bot);
    return bot;
}

void BotOpponent::stop() {
    player_.reset();
    bot_turn_ = false;
}

namespace {

bot::Difficulty difficulty_of(game::BotLevel level) {
    switch (level) {
    case game::BotLevel::EASY:
        return bot::Difficulty::EASY;
    case game::BotLevel::HARD:
        return bot::Difficulty::HARD;
    case game::BotLevel::MEDIUM:
        break;
    }

    return bot::Difficulty::MEDIUM;
}

}  // namespace

std::optional<bot::PlayerOptions> bot_options(const game::MatchTeams& teams, game::ComputerPlayer computer) {
    bot::PlayerOptions options;
    bool any = false;
    for (std::size_t team = 0; team < teams.teams().size() && team < options.teams.size(); ++team) {
        options.teams.at(team) = teams.played_by_bot(team, computer);
        options.difficulties.at(team) = difficulty_of(teams.bot_level(team));
        any = any || options.teams.at(team);
    }

    return any ? std::optional(options) : std::nullopt;
}

void pass_escape(controls::Devices& own, controls::Devices& bot) {
    const bool down = own.down(controls::Key::ESCAPE);
    if (bot.down(controls::Key::ESCAPE) == down) {
        return;
    }

    static_cast<void>(bot.apply(controls::KeyEvent{.key = controls::Key::ESCAPE, .down = down}));
    if (down) {
        own.set_latch(controls::Key::ESCAPE, controls::Latch::ONCE);
    }
}

}  // namespace wh::app
