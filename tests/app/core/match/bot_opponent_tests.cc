// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as an offline match's opponent: which teams it plays, the keys the
// match reads on their turns, the player's Escape on them, and the
// player's look around on them.
#include <match/bot_opponent.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/bot/crafting.hh>
#include <wh/bot/player.hh>
#include <wh/controls/actions/action.hh>
#include <wh/controls/actions/action_reader.hh>
#include <wh/controls/actions/binding_set.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/controls/events/mouse_button.hh>
#include <wh/controls/events/pointer_button_event.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/crafting.hh>

#include <support/builtin_schemes_program.hh>
#include <support/installed_schemes.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>

using wh::app::BotOpponent;
using wh::controls::Devices;
using wh::controls::Key;
using wh::controls::KeyEvent;
using wh::game::Match;
using wh::game::MatchTeams;

namespace {

constexpr std::uint64_t FRAME_MS = 20;
// More frames than the match takes to start its first turn.
constexpr std::int32_t MOST_FRAMES = 2000;
constexpr std::uint32_t MAP_SEED = 1234;
// The match is shown, as the app shows it: its Escape menu is a picture.
constexpr std::int32_t SHOWN_WIDTH = 640;
constexpr std::int32_t SHOWN_HEIGHT = 480;

MatchTeams two_teams() {
    MatchTeams teams;
    for (std::int8_t team = 0; team < 2; ++team) {
        wh::assets::Team saved;
        saved.name = wh::assets::make_team_name(std::format("Team {}", team));
        REQUIRE(teams.add(saved, team));
    }

    return teams;
}

// An offline match of `teams` on `game`'s folder, the player's keys read
// with `bindings`.
Match started(const wh::match_setup::test::SyntheticGame& game, const MatchTeams& teams,
              const wh::controls::BindingSet& bindings = wh::controls::default_bindings(),
              const wh::sim::setup::BtChoice& bt = {}) {
    wh::testing::install_match_files(game);
    return Match::start({.scheme = wh::game::MatchScheme(wh::assets::test::made_builtin_schemes()),
                         .teams = teams,
                         .map = wh::game::seeded_map(MAP_SEED),
                         .rolling_seed = 1,
                         .bt = bt},
                        game.folder().root(), wh::testing::folder_builtin_schemes(game.folder().root()), bindings)
        .value();
}

// An offline match of `teams` on a game folder the test writes, shown.
struct Offline {
    explicit Offline(const MatchTeams& teams,
                     const wh::controls::BindingSet& bindings = wh::controls::default_bindings(),
                     const wh::sim::setup::BtChoice& bt = {})
        : match(started(game, teams, bindings, bt)) {
        REQUIRE(match.show(SHOWN_WIDTH, SHOWN_HEIGHT, {}));
    }

    wh::match_setup::test::SyntheticGame game;
    Match match;
};

// Up gives a team the bot, and down from the player WA's computer.
constexpr wh::match_setup::StepWay TO_BOT = wh::match_setup::StepWay::UP;
constexpr wh::match_setup::StepWay TO_WA = wh::match_setup::StepWay::DOWN;

}  // namespace

TEST_CASE("the bot plays the teams Match setup gave it, by their places", "[bot-opponent]") {
    MatchTeams teams = two_teams();
    CHECK_FALSE(wh::app::bot_options(wh::app::bot_teams(teams)));

    teams.step_player(1, TO_BOT);
    REQUIRE(wh::app::bot_options(wh::app::bot_teams(teams)).has_value());
    const wh::bot::PlayerOptions options =
        wh::app::bot_options(wh::app::bot_teams(teams)).value_or(wh::bot::PlayerOptions{});
    CHECK_FALSE(options.teams.at(0));
    CHECK(options.teams.at(1));
    CHECK_FALSE(options.teams.at(2));
    CHECK(options.difficulties.at(1) == wh::bot::Difficulty::MEDIUM);

    // Each team at the level Match setup gave it.
    teams.step_player(0, TO_BOT);
    teams.step_bot_level(0, wh::match_setup::StepWay::DOWN);
    teams.step_bot_level(1, wh::match_setup::StepWay::UP);
    const wh::bot::PlayerOptions levels =
        wh::app::bot_options(wh::app::bot_teams(teams)).value_or(wh::bot::PlayerOptions{});
    CHECK(levels.difficulties.at(0) == wh::bot::Difficulty::EASY);
    CHECK(levels.difficulties.at(1) == wh::bot::Difficulty::HARD);
    teams.step_bot_level(1, wh::match_setup::StepWay::UP);
    CHECK(wh::app::bot_options(wh::app::bot_teams(teams)).value_or(wh::bot::PlayerOptions{}).difficulties.at(1) ==
          wh::bot::Difficulty::EXPERT);

    // And with the personality it gave it, the same in both.
    constexpr std::array PERSONALITIES{
        std::pair{wh::game::BotPersonality::BALANCED, wh::bot::Personality::BALANCED},
        std::pair{wh::game::BotPersonality::RECKLESS, wh::bot::Personality::RECKLESS},
        std::pair{wh::game::BotPersonality::TACTICAL, wh::bot::Personality::TACTICAL},
        std::pair{wh::game::BotPersonality::VENGEFUL, wh::bot::Personality::VENGEFUL},
        std::pair{wh::game::BotPersonality::KNOCK_OFF_ARTIST, wh::bot::Personality::KNOCK_OFF_ARTIST},
    };
    for (const auto& [chosen, played] : PERSONALITIES) {
        CHECK(teams.bot_personality(1) == chosen);
        CHECK(wh::app::bot_options(wh::app::bot_teams(teams)).value_or(wh::bot::PlayerOptions{}).personalities.at(1) ==
              played);
        teams.step_bot_personality(1, wh::match_setup::StepWay::UP);
    }
}

TEST_CASE("the bot leaves the teams WA's computer plays", "[bot-opponent]") {
    MatchTeams teams = two_teams();
    teams.step_player(1, TO_WA);
    CHECK_FALSE(wh::app::bot_options(wh::app::bot_teams(teams)));

    teams.step_player(0, TO_BOT);
    const wh::bot::PlayerOptions options =
        wh::app::bot_options(wh::app::bot_teams(teams)).value_or(wh::bot::PlayerOptions{});
    CHECK(options.teams.at(0));
    CHECK_FALSE(options.teams.at(1));
}

TEST_CASE("the player's Escape goes down and up on the bot's keys too, its press taken on the player's",
          "[bot-opponent]") {
    Devices own;
    Devices bot;
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = true}));
    wh::app::pass_escape(own, bot);
    CHECK(bot.down(Key::ESCAPE));
    CHECK(bot.presses(Key::ESCAPE) == 1);
    CHECK(own.latch(Key::ESCAPE) == wh::controls::Latch::ONCE);
    // Held, it is pressed once.
    wh::app::pass_escape(own, bot);
    CHECK(bot.presses(Key::ESCAPE) == 1);

    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = false}));
    wh::app::pass_escape(own, bot);
    CHECK_FALSE(bot.down(Key::ESCAPE));
    CHECK(own.latch(Key::ESCAPE) == wh::controls::Latch::NONE);
}

TEST_CASE("a match whose teams are all the player's reads the player's keys", "[bot-opponent]") {
    const MatchTeams teams = two_teams();
    Offline offline(teams);
    BotOpponent bot;
    Devices own;
    std::uint64_t now = 0;
    for (std::int32_t frame = 0; frame < MOST_FRAMES; ++frame) {
        REQUIRE(&bot.keys(offline.match, wh::app::bot_teams(teams), own, now) == &own);
        offline.match.advance(now, own);
        now += FRAME_MS;
    }
}

TEST_CASE("on the bot's turn the match reads the bot's keys, and the player's Escape opens the menu",
          "[bot-opponent]") {
    MatchTeams teams = two_teams();
    teams.step_player(0, TO_BOT);
    teams.step_player(1, TO_BOT);
    Offline offline(teams);
    BotOpponent bot;
    Devices own;
    std::uint64_t now = 0;
    bool bot_turn = false;
    for (std::int32_t frame = 0; frame < MOST_FRAMES && !bot_turn; ++frame) {
        Devices& keys = bot.keys(offline.match, wh::app::bot_teams(teams), own, now);
        bot_turn = &keys != &own;
        offline.match.advance(now, keys);
        now += FRAME_MS;
    }

    REQUIRE(bot_turn);
    // The player's cursor is free, as over another window: the bot's keys go
    // in all the same.
    wh::controls::WindowState free = own.window();
    free.captured = false;
    own.set_window(free);
    CHECK(bot.keys(offline.match, wh::app::bot_teams(teams), own, now).window().captured);
    free.captured = true;
    own.set_window(free);
    const auto play_frame = [&] {
        offline.match.advance(now, bot.keys(offline.match, wh::app::bot_teams(teams), own, now));
        now += FRAME_MS;
    };
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = true}));
    play_frame();
    REQUIRE(offline.match.escape_menu() == wh::game::EscapeMenuShown::MENU);
    // While the menu shows the player has the keys, and the Escape still
    // held doesn't close it.
    play_frame();
    play_frame();
    CHECK(&bot.keys(offline.match, wh::app::bot_teams(teams), own, now) == &own);
    CHECK(offline.match.escape_menu() == wh::game::EscapeMenuShown::MENU);
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = false}));
    play_frame();
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = true}));
    play_frame();
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = false}));
    play_frame();
    CHECK(offline.match.escape_menu() == wh::game::EscapeMenuShown::NONE);

    // Stopped, the bot starts again on the next frame of a match.
    bot.stop();
    bool again = false;
    for (std::int32_t frame = 0; frame < MOST_FRAMES && !again; ++frame) {
        Devices& keys = bot.keys(offline.match, wh::app::bot_teams(teams), own, now);
        again = &keys != &own;
        offline.match.advance(now, keys);
        now += FRAME_MS;
    }

    CHECK(again);
}

TEST_CASE("an Expert team orders its bench once a turn, or a few times where what it makes comes at once",
          "[bot-opponent][crafting]") {
    using wh::sim::CraftingPace;
    for (const CraftingPace pace : {CraftingPace::WAIT_A_TURN, CraftingPace::SAME_TURN}) {
        CAPTURE(pace);
        MatchTeams teams = two_teams();
        for (std::size_t team = 0; team < 2; ++team) {
            teams.step_player(team, TO_BOT);
            teams.step_bot_level(team, wh::match_setup::StepWay::UP);
            teams.step_bot_level(team, wh::match_setup::StepWay::UP);
        }

        Offline offline(
            teams, wh::controls::default_bindings(),
            {.on = true, .crafting = {.on = true, .starting_parts = wh::sim::PartSupply::LOTS, .pace = pace}});
        BotOpponent bot;
        Devices own;
        std::uint64_t now = 0;
        const auto orders = [&] {
            const wh::sim::MatchState& state = offline.match.state();
            return std::max(wh::sim::bench_of(state, 1)->next_order, wh::sim::bench_of(state, 2)->next_order);
        };
        const auto play_frame = [&] {
            offline.match.advance(now, bot.keys(offline.match, wh::app::bot_teams(teams), own, now));
            now += FRAME_MS;
        };
        for (std::int32_t frame = 0; frame < MOST_FRAMES && orders() == 0; ++frame) {
            play_frame();
        }

        // Longer than the player waits for its bench, and shorter than a turn.
        constexpr std::int32_t A_WHILE = 100;
        for (std::int32_t frame = 0; frame < A_WHILE; ++frame) {
            play_frame();
        }

        // It makes what it can, but only may break something down once its parts
        // are spent: past the second order luck decides.
        CHECK(orders() >= (pace == CraftingPace::SAME_TURN ? 2 : 1));
        CHECK(orders() <= wh::bot::most_orders(pace));
    }
}

TEST_CASE("on the bot's turn the player's second button shows their weapons, shut once the turn is theirs again",
          "[bot-opponent]") {
    // More frames than the bot's turn takes to end.
    constexpr std::int32_t MOST_TURN_FRAMES = 40'000;

    MatchTeams teams = two_teams();
    teams.step_player(1, TO_BOT);
    Offline offline(teams);
    BotOpponent bot;
    Devices own;
    std::uint64_t now = 0;
    bool bot_turn = false;
    for (std::int32_t frame = 0; frame < MOST_FRAMES && !bot_turn; ++frame) {
        Devices& keys = bot.keys(offline.match, wh::app::bot_teams(teams), own, now);
        bot_turn = &keys != &own;
        offline.match.advance(now, keys);
        now += FRAME_MS;
    }

    REQUIRE(bot_turn);
    CHECK_FALSE(offline.match.looks_at_weapons());
    const auto play_frame = [&] {
        Devices& keys = bot.keys(offline.match, wh::app::bot_teams(teams), own, now);
        offline.match.advance(now, keys);
        now += FRAME_MS;
        return &keys != &own;
    };
    static_cast<void>(
        own.apply(wh::controls::PointerButtonEvent{.button = wh::controls::MouseButton::RIGHT, .down = true}));
    REQUIRE(play_frame());
    static_cast<void>(
        own.apply(wh::controls::PointerButtonEvent{.button = wh::controls::MouseButton::RIGHT, .down = false}));
    REQUIRE(play_frame());
    CHECK(offline.match.looks_at_weapons());

    bool theirs = false;
    for (std::int32_t frame = 0; frame < MOST_TURN_FRAMES && !theirs; ++frame) {
        theirs = !play_frame();
    }

    REQUIRE(theirs);
    CHECK_FALSE(offline.match.looks_at_weapons());
}

TEST_CASE("on the bot's turn the match reads its keys with WA's bindings, and the player's own on theirs",
          "[bot-opponent]") {
    // More frames than the bot's turn takes to end.
    constexpr std::int32_t MOST_TURN_FRAMES = 40'000;

    // The player walks and aims with A, D, W and S, not the arrows the
    // bot's hands press.
    wh::controls::BindingSet players = wh::controls::default_bindings();
    players.bind(wh::controls::Action::WALK_LEFT, {{.control = Key::A}});
    players.bind(wh::controls::Action::WALK_RIGHT, {{.control = Key::D}});
    players.bind(wh::controls::Action::AIM_UP, {{.control = Key::W}});
    players.bind(wh::controls::Action::AIM_DOWN, {{.control = Key::S}});
    REQUIRE(players != wh::controls::default_bindings());

    MatchTeams teams = two_teams();
    teams.step_player(1, TO_BOT);
    Offline offline(teams, players);
    const auto bindings = [&offline] { return offline.match.input()->reader().bindings(); };
    BotOpponent bot;
    Devices own;
    std::uint64_t now = 0;
    const auto play_frame = [&] {
        Devices& keys = bot.keys(offline.match, wh::app::bot_teams(teams), own, now);
        offline.match.advance(now, keys);
        now += FRAME_MS;
        return &keys != &own;
    };

    bool bot_turn = false;
    for (std::int32_t frame = 0; frame < MOST_FRAMES && !bot_turn; ++frame) {
        CHECK(bindings() == players);
        bot_turn = play_frame();
    }

    REQUIRE(bot_turn);
    CHECK(bindings() == wh::controls::default_bindings());

    // In the Escape menu the player's keys are read with their own.
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = true}));
    play_frame();
    REQUIRE(offline.match.escape_menu() == wh::game::EscapeMenuShown::MENU);
    play_frame();
    CHECK(bindings() == players);
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = false}));
    play_frame();
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = true}));
    play_frame();
    static_cast<void>(own.apply(KeyEvent{.key = Key::ESCAPE, .down = false}));
    play_frame();
    REQUIRE(offline.match.escape_menu() == wh::game::EscapeMenuShown::NONE);
    REQUIRE(play_frame());
    CHECK(bindings() == wh::controls::default_bindings());

    bool theirs = false;
    for (std::int32_t frame = 0; frame < MOST_TURN_FRAMES && !theirs; ++frame) {
        theirs = !play_frame();
    }

    REQUIRE(theirs);
    CHECK(bindings() == players);
}

TEST_CASE("every team the bot plays keeps to the rules Match setup chose, and to none by default", "[bot-opponent]") {
    MatchTeams teams = two_teams();
    teams.step_player(1, TO_BOT);
    constexpr std::array RULES{
        std::pair{wh::game::BotRules::NONE, wh::bot::SchemeRules::NONE},
        std::pair{wh::game::BotRules::SHOPPER, wh::bot::SchemeRules::SHOPPER},
        std::pair{wh::game::BotRules::ROPER, wh::bot::SchemeRules::ROPER},
        std::pair{wh::game::BotRules::FORT, wh::bot::SchemeRules::FORT},
        std::pair{wh::game::BotRules::BNG, wh::bot::SchemeRules::BNG},
    };
    for (const auto& [chosen, played] : RULES) {
        CHECK(teams.bot_rules() == chosen);
        const std::optional<wh::bot::PlayerOptions> options = wh::app::bot_options(wh::app::bot_teams(teams));
        REQUIRE(options.has_value());
        CHECK(options.value_or(wh::bot::PlayerOptions{}).rules == played);
        teams.step_bot_rules(wh::match_setup::StepWay::UP);
    }
}
