// SPDX-License-Identifier: GPL-3.0-or-later
// The bot in an online match: two machines, the host's and a joined
// player's, each with its own match over the two ends of one connection
// inside the test. The host's bot plays the host's team a turn and longer,
// and both machines keep the same match; another player's machine plays no
// bot whatever it is told.
#include <match/bot_opponent.hh>
#include <match/bot_teams.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/assets/maps/map.hh>
#include <wh/bot/match_facts.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/game/match/frame_clock.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/rounds/online_round.hh>
#include <wh/match_setup/online_request.hh>
#include <wh/protocol/lobby/messages.hh>
#include <wh/protocol/lobby/version_info.hh>

#include <support/builtin_schemes_program.hh>
#include <support/installed_schemes.hh>
#include <support/session_links.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>
#include <support/waiting.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace lobby = wh::protocol::lobby;

using wh::app::BotOpponent;
using wh::app::BotTeam;
using wh::app::BotTeams;
using wh::assets::SchemeOption;
using wh::controls::Devices;
using wh::controls::Key;
using wh::controls::KeyEvent;
using wh::game::FrameClock;
using wh::game::Match;
using wh::game::MatchEnd;
using wh::match_setup::OnlineChoices;
using wh::match_setup::OnlineTeam;

constexpr std::uint8_t HOST_ROW = 0;
constexpr std::uint8_t GUEST_ROW = 1;
constexpr std::uint32_t HOST_TEAM = 1;
constexpr std::uint32_t GUEST_TEAM = 2;
// The turn's time, more than the bot takes to think and play.
constexpr std::uint8_t TURN_SECONDS = 20;
// The app's time either machine plays at most.
constexpr std::uint64_t MOST_TIME_MS = 60ULL * 60 * 1000;
constexpr std::uint64_t LATE_FRAMES = 15;

OnlineTeam human_team(std::uint8_t player, std::uint8_t colour, std::string_view name) {
    constexpr std::uint8_t WORMS = 2;

    OnlineTeam team{};
    team[lobby::team::OWNER] = player;
    team[lobby::team::COLOUR] = colour;
    std::ranges::transform(name, std::next(team.begin(), lobby::team::NAME),
                           [](char letter) { return static_cast<std::uint8_t>(letter); });
    team[lobby::team::WORMS] = WORMS;
    team[lobby::team::ACTIVE] = 1;
    return team;
}

// data\current.thm of a generated map.
std::vector<std::uint8_t> generated_map() {
    std::vector<std::uint8_t> file{2, 0, 0, 0};
    wh::assets::MapHeader header;
    header.seed = 1234;
    header.object_seed = 5678;
    header.terrain_word = 3;
    const auto bytes = wh::assets::write_map_header(header);
    file.insert(file.end(), bytes.begin(), bytes.end());
    return file;
}

// The round as the host's lobby started it, for the machine of
// `local_slot`: a team each, by a scheme with no wait before a turn, and a
// round over after a turn each.
OnlineChoices round_choices(std::uint8_t local_slot) {
    constexpr std::int32_t INTERMEDIATE = 2;
    constexpr std::uint8_t NONE = 0;
    // Negative: seconds, not minutes.
    constexpr auto ROUND_SECONDS = static_cast<std::uint8_t>(-(TURN_SECONDS + 1));

    OnlineChoices choices;
    const wh::assets::SchemeBody scheme = wh::assets::test::made_builtin_schemes().load(INTERMEDIATE);
    std::ranges::copy(scheme.bytes, choices.scheme.begin());
    choices.scheme.at(std::to_underlying(SchemeOption::HOT_SEAT_DELAY)) = NONE;
    choices.scheme.at(std::to_underlying(SchemeOption::RETREAT_TIME)) = NONE;
    choices.scheme.at(std::to_underlying(SchemeOption::TURN_TIME)) = TURN_SECONDS;
    choices.scheme.at(std::to_underlying(SchemeOption::ROUND_TIME)) = ROUND_SECONDS;
    choices.scheme.at(std::to_underlying(SchemeOption::SUDDEN_DEATH)) = NONE;
    choices.builtin_scheme = -1;
    const lobby::VersionBlob blob = lobby::encode_version_info({});
    for (const auto& [row, nick] :
         {std::pair<std::uint8_t, std::string_view>{HOST_ROW, "Host"}, {GUEST_ROW, "Guest"}}) {
        auto& player = choices.players.at(row);
        std::ranges::transform(nick, std::next(player.begin(), lobby::row::NICK),
                               [](char letter) { return static_cast<std::uint8_t>(letter); });
        std::ranges::copy(blob, std::next(player.begin(), lobby::row::BLOB));
        player.at(lobby::row::PRESENT) = 1;
    }

    choices.teams[0] = human_team(HOST_ROW, 2, "Host team");
    choices.teams[1] = human_team(GUEST_ROW, 0, "Guest team");
    choices.map_thm = generated_map();
    choices.seed = 0xC0FFEE;
    choices.logic_version = 500;
    choices.from_wormnet = true;
    choices.local_slot = local_slot;
    choices.local_name = local_slot == HOST_ROW ? "Host" : "Guest";
    return choices;
}

bool any_key_down(const Devices& devices) {
    return std::ranges::any_of(std::views::iota(std::size_t{0}, wh::controls::KEY_COUNT),
                               [&devices](std::size_t key) { return devices.down(static_cast<Key>(key)); });
}

// Both machines' matches, and the bot and the keys of each.
struct Machines {
    Machines() : host(started(HOST_ROW)), guest(started(GUEST_ROW)) {}

    [[nodiscard]] Match started(std::uint8_t local_slot) {
        // Quick animations: a hurt worm lands, and the turn ends.
        wh::testing::install_match_files(game, wh::testing::Sky::PAINTED, wh::testing::WindArrows::DRAWN,
                                         wh::testing::QUICK_SPRITES);
        auto& end = local_slot == HOST_ROW ? wire.host_end : wire.client_end;
        // The host's recording is marked for its bot.
        std::vector<std::size_t> bots;
        if (local_slot == HOST_ROW) {
            bots.push_back(HOST_TEAM - 1);
        }

        auto match =
            Match::start_online({.choices = round_choices(local_slot),
                                 .links = {&end},
                                 .before = std::nullopt,
                                 .rounds_before = 0,
                                 .bot_teams = std::move(bots)},
                                game.folder().root(), wh::testing::folder_builtin_schemes(game.folder().root()),
                                wh::controls::default_bindings());
        REQUIRE(match.has_value());
        return std::move(match).value();
    }

    // A frame of each machine, each app told that the bot plays `teams`.
    void frame(const BotTeams& teams) {
        Devices& hosts = host_bot.keys(host, teams, host_own, now);
        Devices& guests = guest_bot.keys(guest, teams, guest_own, now);
        host_bots = &hosts != &host_own;
        bot_pressed = bot_pressed || (host_bots && any_key_down(hosts));
        guest_bots = &guests != &guest_own;
        // The bot thinks on a thread of its own, by the clock on the wall: a
        // frame of its turn takes its time, as the app's do, until the hands
        // hold a key. The rest go by at once.
        if (host_bots && !any_key_down(hosts)) {
            const auto due = std::chrono::steady_clock::now() + std::chrono::milliseconds(FrameClock::FRAME_MS);
            REQUIRE(wh::test::until([due] { return std::chrono::steady_clock::now() >= due; }));
        }

        host.advance(now, hosts);
        // A guest who falls behind catches up on what came every so often.
        if (!guest_behind || (now / FrameClock::FRAME_MS) % LATE_FRAMES == 0) {
            guest.advance(now, guests);
        }

        now += FrameClock::FRAME_MS;
    }

    wh::match_setup::test::SyntheticGame game;
    wh::protocol::test::Wire wire;
    Match host;
    Match guest;
    BotOpponent host_bot;
    BotOpponent guest_bot;
    Devices host_own;
    Devices guest_own;
    std::uint64_t now = 0;
    // Whether each machine read its bot's keys at the last frame.
    bool host_bots = false;
    bool guest_bots = false;
    // Whether the host's bot ever had a key down.
    bool bot_pressed = false;
    // The guest's machine shows only one frame in LATE_FRAMES.
    bool guest_behind = false;
};

// The bot on every team, as no lobby gives it: each machine takes only what
// is its own to play.
BotTeams every_team() {
    BotTeams teams;
    teams.fill(BotTeam{});
    return teams;
}

// How a round of both machines went.
struct Played {
    // The teams whose turns the host's bot had, and the frames of them.
    std::set<std::uint32_t> bot_turns;
    std::uint32_t bot_frames = 0;
    // The steps both machines' states were compared at.
    std::size_t compared = 0;
};

// The round played to its end on both machines, `each_frame` before every
// frame: both machines' states compared after every tenth step (a checksum
// of the whole state is slow to take), and no bot ever on the guest's.
Played play_to_the_end(Machines& machines, const std::function<void()>& each_frame) {
    constexpr std::size_t COMPARED_EVERY = 10;

    Played played;
    std::map<std::size_t, std::uint32_t> host_states;
    std::map<std::size_t, std::uint32_t> guest_states;
    while (machines.now <= MOST_TIME_MS && !(machines.host.end() && machines.guest.end())) {
        const std::uint32_t team = wh::bot::turn_of(machines.host.state()).team;
        each_frame();
        machines.frame(every_team());
        REQUIRE_FALSE(machines.guest_bots);
        if (machines.host_bots) {
            ++played.bot_frames;
            played.bot_turns.insert(team);
        }

        for (const auto& [match, states] :
             {std::pair{&machines.host, &host_states}, std::pair{&machines.guest, &guest_states}}) {
            if (match->steps() % COMPARED_EVERY == 0) {
                states->try_emplace(match->steps(), match->checksum());
            }
        }
    }

    CHECK(machines.host.end() == MatchEnd::ROUND_ENDED);
    CHECK(machines.guest.end() == MatchEnd::ROUND_ENDED);
    for (const auto& [step, checksum] : host_states) {
        if (const auto guest = guest_states.find(step); guest != guest_states.end()) {
            CHECK(guest->second == checksum);
            ++played.compared;
        }
    }

    // A machine that falls behind shows fewer of its steps.
    CHECK(played.compared >= machines.host.steps() / COMPARED_EVERY / (machines.guest_behind ? LATE_FRAMES : 2));
    return played;
}

}  // namespace

TEST_CASE("the host's bot plays the host's team online, and both machines keep the same match", "[bot-opponent]") {
    Machines machines;
    const Played played = play_to_the_end(machines, [] {});
    // The bot had the host's turns alone, and thought and played.
    CHECK(played.bot_turns == std::set<std::uint32_t>{HOST_TEAM});
    CHECK(played.bot_frames > wh::bot::PLAYER_THINK_STEPS);
    CHECK(machines.bot_pressed);

    // The host's recording says the bot played; the guest's knows nothing
    // of it.
    const auto hosted = machines.host.save_recording();
    const auto joined = machines.guest.save_recording();
    REQUIRE(hosted.has_value());
    REQUIRE(joined.has_value());
    CHECK(hosted->value().name.ends_with(" [Online] @Host (B&T bot), Guest.WAgame"));
    CHECK(joined->value().name.ends_with(" [Online] Host, @Guest.WAgame"));
}

TEST_CASE("an Escape menu over the bot's online turn and a guest who falls behind leave both machines the same match",
          "[bot-opponent]") {
    // The frames of the bot's turn the menu opens at, as its hands are at
    // their plan, and shuts at.
    constexpr std::uint32_t OPENS_AT = wh::bot::PLAYER_THINK_STEPS + 20;
    constexpr std::uint32_t SHUTS_AT = OPENS_AT + 60;
    constexpr std::uint32_t KEY_FRAMES = 3;
    constexpr std::int32_t SHOWN_WIDTH = 640;
    constexpr std::int32_t SHOWN_HEIGHT = 480;

    Machines machines;
    REQUIRE(machines.host.show(SHOWN_WIDTH, SHOWN_HEIGHT, {}));
    machines.guest_behind = true;
    std::uint32_t turn_frames = 0;
    bool menu_shown = false;
    const Played played = play_to_the_end(machines, [&] {
        turn_frames += wh::bot::turn_of(machines.host.state()).team == HOST_TEAM ? 1U : 0U;
        const bool down = (turn_frames >= OPENS_AT && turn_frames < OPENS_AT + KEY_FRAMES) ||
                          (turn_frames >= SHUTS_AT && turn_frames < SHUTS_AT + KEY_FRAMES);
        if (machines.host_own.down(Key::ESCAPE) != down) {
            static_cast<void>(machines.host_own.apply(KeyEvent{.key = Key::ESCAPE, .down = down}));
        }

        // Under the menu the match goes on, and the bot's keys don't.
        if (machines.host.escape_menu() != wh::game::EscapeMenuShown::NONE) {
            menu_shown = true;
            CHECK(&machines.host_bot.keys(machines.host, every_team(), machines.host_own, machines.now) ==
                  &machines.host_own);
        }
    });
    CHECK(menu_shown);
    CHECK(machines.host.escape_menu() == wh::game::EscapeMenuShown::NONE);
    CHECK(played.bot_turns == std::set<std::uint32_t>{HOST_TEAM});
}

TEST_CASE("the bot may play only the host's teams, on the host's machine", "[bot-opponent]") {
    const Machines machines;
    const BotTeams hosts = wh::app::hosts_bot_teams(every_team(), machines.host.state());
    CHECK(hosts.at(HOST_TEAM - 1) == BotTeam{});
    CHECK_FALSE(hosts.at(GUEST_TEAM - 1).has_value());
    CHECK(std::ranges::count_if(hosts, [](const auto& level) { return level.has_value(); }) == 1);
    CHECK(wh::app::hosts_bot_teams(every_team(), machines.guest.state()) == BotTeams{});
    CHECK_FALSE(wh::app::bot_options(wh::app::hosts_bot_teams(every_team(), machines.guest.state())));
}
