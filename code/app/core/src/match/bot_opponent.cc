// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as an opponent, offline or in a game the player hosts.
#include <match/bot_opponent.hh>

#include <wh/bot/crafting.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/player.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>
#include <wh/controls/actions/action_reader.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/devices/latch.hh>
#include <wh/controls/devices/window_state.hh>
#include <wh/controls/events/input_event.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/game/match/bot_rules.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/sdl/random.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace wh::app {

namespace {

// How long a turn's orders to the bench may hold the player up: the steps
// that take them come within it but when a player's machine lags.
constexpr std::uint64_t MOST_BENCH_MS = 1000;

// Whether team `team` of `state` is one the player at this machine plays,
// or the bot in the player's place: in an offline match every team but WA's
// computer's.
bool own_team(const sim::MatchState& state, std::uint32_t team) {
    if (team == 0 || team > std::min<std::size_t>(state.settings.team_count, state.settings.roster.size())) {
        return false;
    }

    const std::int8_t player = state.settings.roster.at(team - 1).player;
    return state.setup.network ? player == state.settings.local_player : player >= 0;
}

}  // namespace

BotOpponent::BotOpponent() = default;

BotOpponent::~BotOpponent() = default;

BotOpponent::BotOpponent(BotOpponent&&) noexcept = default;

BotOpponent& BotOpponent::operator=(BotOpponent&&) noexcept = default;

controls::Devices& BotOpponent::keys(game::Match& match, const BotTeams& teams, controls::Devices& own,
                                     std::uint64_t now_ms) {
    controls::MatchInput* input = match.input();
    if (input == nullptr) {
        return own;
    }

    const bool online = match.online();
    if (match.escape_menu() != game::EscapeMenuShown::NONE) {
        read_bot_keys(*input, false);
        // An online match's turns go on under the menu.
        if (player_ && online) {
            player_->sit_out(match.state());
        }

        return own;
    }

    if (!player_) {
        const std::optional<bot::PlayerOptions> options =
            bot_options(online ? hosts_bot_teams(teams, match.state()) : teams);
        if (!options) {
            return own;
        }

        player_ = std::make_unique<bot::Player>(*options);
        options_ = *options;
    }

    const bool at_bench = use_bench(match, bot::turn_of(match.state()), now_ms);
    read_bot_keys(*input, player_->plays(bot::turn_of(match.state()).team));

    controls::Devices& bot = player_->devices();
    controls::WindowState window = own.window();
    // The match doesn't wait for a player who let go of the cursor, for
    // another window or a page over the match: the bot's keys go in all the
    // same.
    window.captured = true;
    bot.set_window(window);
    const bool turn = at_bench || player_->act({.state = match.state(),
                                                .input = *input,
                                                .devices = bot,
                                                .now_ms = now_ms,
                                                .timing = match.timing_phase(),
                                                .online = online},
                                               *input);
    // What the player pressed while the bot played is not theirs to play.
    if (!turn && bot_turn_) {
        own.resync_keyboard();
        match.stop_looking();
    }

    bot_turn_ = turn;
    if (!turn) {
        // A team WA's computer plays is no player's.
        const sim::MatchState& state = match.state();
        const std::uint32_t team = bot::turn_of(state).team;
        if (own_team(state, team)) {
            own_team_ = team;
        }

        return own;
    }

    match.look_around(own, static_cast<std::int32_t>(looked_at(match, teams)), now_ms);
    pass_escape(own, bot);
    return bot;
}

bool BotOpponent::use_bench(game::Match& match, const bot::Turn& turn, std::uint64_t now_ms) {
    const sim::MatchState& state = match.state();
    const sim::CraftingSetup& crafting = state.setup.bt.crafting;
    // Between turns no team has one, so two turns running of a lone worm's
    // are two.
    if (turn.team != crafted_for_.team || turn.worm != crafted_for_.worm) {
        crafted_for_ = turn;
        order_given_.reset();
        orders_left_ = crafting.on && player_->plays(turn.team) ? bot::most_orders(crafting.pace) : 0;
        bench_until_ms_ = now_ms + MOST_BENCH_MS;
    }

    const sim::CraftingBench* const bench = sim::bench_of(state, static_cast<std::int32_t>(turn.team));
    if (bench == nullptr || now_ms >= bench_until_ms_) {
        orders_left_ = 0;
        return false;
    }

    if (order_given_ == bench->next_order) {
        return true;
    }

    order_given_.reset();
    if (orders_left_ == 0) {
        return false;
    }

    --orders_left_;
    const std::size_t team = turn.team - 1;
    const auto order = bot::craft_choice(state, turn.team, options_.difficulties.at(team),
                                         options_.personalities.at(team), sdl::random_bits());
    const std::int32_t number = bench->next_order;
    if (!order || match.craft(*order) != sim::CraftRefusal::NONE) {
        orders_left_ = 0;
        return false;
    }

    // What is made comes at a later turn, so this one needn't wait for it.
    if (crafting.pace == sim::CraftingPace::WAIT_A_TURN) {
        return false;
    }

    order_given_ = number;
    return true;
}

void BotOpponent::read_bot_keys(controls::MatchInput& input, bool bots) {
    if (bots && !players_bindings_) {
        players_bindings_ = input.reader().bindings();
        input.set_bindings(controls::default_bindings());
    } else if (!bots && players_bindings_) {
        input.set_bindings(*std::move(players_bindings_));
        players_bindings_.reset();
    }
}

void BotOpponent::stop() {
    player_.reset();
    players_bindings_.reset();
    bot_turn_ = false;
    crafted_for_ = {};
    orders_left_ = 0;
    order_given_.reset();
    own_team_ = 0;
}

std::uint32_t BotOpponent::looked_at(const game::Match& match, const BotTeams& teams) const {
    if (own_team_ != 0) {
        return own_team_;
    }

    const sim::MatchState& state = match.state();
    const std::size_t count = std::min<std::size_t>(state.settings.team_count, teams.size());
    for (std::size_t team = 0; team < count; ++team) {
        const auto number = static_cast<std::uint32_t>(team + 1);
        if (!teams.at(team) && own_team(state, number)) {
            return number;
        }
    }

    return 0;
}

namespace {

bot::Difficulty difficulty_of(game::BotLevel level) {
    switch (level) {
    case game::BotLevel::EASY:
        return bot::Difficulty::EASY;
    case game::BotLevel::HARD:
        return bot::Difficulty::HARD;
    case game::BotLevel::EXPERT:
        return bot::Difficulty::EXPERT;
    case game::BotLevel::MEDIUM:
        break;
    }

    return bot::Difficulty::MEDIUM;
}

bot::Personality personality_of(game::BotPersonality personality) {
    switch (personality) {
    case game::BotPersonality::RECKLESS:
        return bot::Personality::RECKLESS;
    case game::BotPersonality::TACTICAL:
        return bot::Personality::TACTICAL;
    case game::BotPersonality::VENGEFUL:
        return bot::Personality::VENGEFUL;
    case game::BotPersonality::KNOCK_OFF_ARTIST:
        return bot::Personality::KNOCK_OFF_ARTIST;
    case game::BotPersonality::BALANCED:
        break;
    }

    return bot::Personality::BALANCED;
}

bot::SchemeRules rules_of(game::BotRules rules) {
    switch (rules) {
    case game::BotRules::SHOPPER:
        return bot::SchemeRules::SHOPPER;
    case game::BotRules::ROPER:
        return bot::SchemeRules::ROPER;
    case game::BotRules::FORT:
        return bot::SchemeRules::FORT;
    case game::BotRules::BNG:
        return bot::SchemeRules::BNG;
    case game::BotRules::NONE:
        break;
    }

    return bot::SchemeRules::NONE;
}

}  // namespace

BotTeams bot_teams(const game::MatchTeams& teams) {
    BotTeams bots;
    for (std::size_t team = 0; team < teams.teams().size() && team < bots.size(); ++team) {
        if (teams.played_by_bot(team)) {
            bots.at(team) = BotTeam{
                .level = teams.bot_level(team), .personality = teams.bot_personality(team), .rules = teams.bot_rules()};
        }
    }

    return bots;
}

BotTeams hosts_bot_teams(const BotTeams& teams, const sim::MatchState& state) {
    // The host is the match's first player, as it is the lobby's first row.
    constexpr std::int8_t HOST = 0;

    BotTeams hosts;
    if (state.settings.local_player != HOST) {
        return hosts;
    }

    for (std::size_t team = 0; team < teams.size(); ++team) {
        if (own_team(state, static_cast<std::uint32_t>(team + 1))) {
            hosts.at(team) = teams.at(team);
        }
    }

    return hosts;
}

std::optional<bot::PlayerOptions> bot_options(const BotTeams& teams) {
    bot::PlayerOptions options;
    bool any = false;
    for (std::size_t team = 0; team < teams.size(); ++team) {
        if (const std::optional<BotTeam>& bot = teams.at(team)) {
            options.teams.at(team) = true;
            options.difficulties.at(team) = difficulty_of(bot->level);
            options.personalities.at(team) = personality_of(bot->personality);
            options.rules = rules_of(bot->rules);
            any = true;
        }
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
