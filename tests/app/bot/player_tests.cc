// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as a player on the test match: it plays only its own teams'
// turns, thinks one through away from the frames, and then presses its
// plan's keys on devices of its own.
#include <bot_match.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/player.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/input_event.hh>
#include <wh/controls/events/key.hh>
#include <wh/sim/checksum/match_checksum.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_state.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>

using namespace wh::bot;

namespace {

// A small budget: the test match's worms stay down where they land, so each
// rehearsal plays long.
constexpr std::int64_t TEST_THINK_FRAMES = 30'000;
// The steps the player gives itself to think: fewer than the app's, more
// than STOP_MARGIN_STEPS.
constexpr std::uint32_t TEST_THINK_STEPS = 50;
// More frames than the player's turn takes.
constexpr std::int32_t MOST_FRAMES = 20'000;
// More looks at a thought than it takes to be ready.
constexpr std::int64_t MOST_SPINS = 10'000'000'000;

PlayerOptions options_for(std::uint32_t team) {
    PlayerOptions options{.teams = {}, .think_frames = TEST_THINK_FRAMES, .think_steps = TEST_THINK_STEPS};
    options.teams.at(team - 1) = true;
    // The thoughts compared here are bound by their frames alone.
    options.timed = false;
    return options;
}

// The thought the player plays on its team's first turn of the test match,
// the match waiting for it.
Thought first_thought(const PlayerOptions& options) {
    const testing::BotMatch match;
    Player player(options);
    auto live = std::make_unique<Rehearsal>(match.moment());
    Hands idle({}, {});
    for (std::int32_t frame = 0; frame < MOST_FRAMES && player.thought() == nullptr; ++frame) {
        wh::controls::MatchInput input = live->moment().input;
        static_cast<void>(player.act(live->moment(), input));
        for (std::int64_t spin = 0; spin < MOST_SPINS && player.thinking(); ++spin) {
            static_cast<void>(player.act(live->moment(), input));
        }

        live->frame(idle);
    }

    const wh::bot::Thought* thought = player.thought();
    REQUIRE(thought != nullptr);
    return thought != nullptr ? *thought : wh::bot::Thought{};
}

// The test match and a player of its first turn's team, over a network or
// not, the thought it started with done and its hands not due yet.
struct ReadyPlayer {
    explicit ReadyPlayer(bool over_network)
        : online(over_network)
        , player(options_for(match.turn.team))
        , live(std::make_unique<Rehearsal>(match.moment())) {
        act(live->state());
        for (std::int64_t spin = 0; spin < MOST_SPINS && player.thinking(); ++spin) {
            act(live->state());
        }

        REQUIRE(player.thought() != nullptr);
        REQUIRE(live->state().data.frame.frame < player.start_step());
    }

    // A frame of the app's on the match as `state` has it.
    void act(const wh::sim::MatchState& state) {
        wh::controls::MatchInput input = live->moment().input;
        const Moment now = live->moment();
        REQUIRE(player.act({.state = state,
                            .input = now.input,
                            .devices = now.devices,
                            .now_ms = now.now_ms,
                            .timing = now.timing,
                            .online = online},
                           input));
    }

    // The match played on with no keys until `step`.
    void idle_until(std::uint32_t step) {
        Hands idle({}, {});
        while (live->state().data.frame.frame < step) {
            live->frame(idle);
        }
    }

    testing::BotMatch match;
    bool online;
    Player player;
    std::unique_ptr<Rehearsal> live;
};

}  // namespace

TEST_CASE("the player tries rope turns too, unless its options say not to", "[player]") {
    const testing::BotMatch match;
    PlayerOptions options = options_for(match.turn.team);
    CHECK(options.rope);
    const Thought with_rope = first_thought(options);
    options.rope = false;
    const Thought without_rope = first_thought(options);
    // The rope's turns take frames on top of the rest of the search's.
    CHECK(with_rope.frames > without_rope.frames);
    CHECK(with_rope.plans_tried > without_rope.plans_tried);
}

TEST_CASE("timed, the player plays a turn whatever its time held, and guesses the luck unless it foresees",
          "[player]") {
    const testing::BotMatch match;
    PlayerOptions options = options_for(match.turn.team);
    options.timed = true;
    CHECK_FALSE(options.foresees);
    const Thought guessing = first_thought(options);
    CHECK_FALSE(guessing.plan.steps.empty());
    CHECK(guessing.weapon != Weapon::NONE);
    options.foresees = true;
    const Thought foreseeing = first_thought(options);
    CHECK_FALSE(foreseeing.plan.steps.empty());
}

TEST_CASE("the player plays each team at its difficulty, Medium unless told", "[player]") {
    const testing::BotMatch match;
    PlayerOptions options = options_for(match.turn.team);
    CHECK(std::ranges::all_of(options.difficulties, [](Difficulty level) { return level == Difficulty::MEDIUM; }));
    const Thought medium = first_thought(options);
    options.difficulties.at(match.turn.team - 1) = Difficulty::EASY;
    const Thought easy = first_thought(options);
    // Easy thinks for a share of the frames.
    CHECK(easy.frames < medium.frames);
}

TEST_CASE("the player keeps to the scheme's rules it is given, and to none unless told", "[player]") {
    const testing::BotMatch match;
    PlayerOptions options = options_for(match.turn.team);
    CHECK(options.rules == SchemeRules::NONE);
    CHECK(is_attack(first_thought(options).weapon));
    // No crate lies on the map: a Shopper's worm may not attack.
    options.rules = SchemeRules::SHOPPER;
    CHECK_FALSE(is_attack(first_thought(options).weapon));
}

TEST_CASE("the player plays only the teams it is given", "[player]") {
    const Player player(options_for(2));
    CHECK(player.plays(2));
    CHECK_FALSE(player.plays(1));
    CHECK_FALSE(player.plays(0));
    CHECK_FALSE(player.plays(MOST_TEAMS + 1));
}

TEST_CASE("another team's turn is left to the app's player", "[player]") {
    testing::BotMatch match;
    const std::uint32_t other = match.turn.team == 1 ? 2 : 1;
    Player player(options_for(other));
    auto live = std::make_unique<Rehearsal>(match.moment());
    wh::controls::MatchInput input = live->moment().input;
    CHECK_FALSE(player.act(live->moment(), input));
    CHECK_FALSE(player.thinking());
    CHECK(player.thought() == nullptr);
}

TEST_CASE("on its team's turn the player thinks, then its hands press the plan's keys from the step it planned from",
          "[player]") {
    const testing::BotMatch match;
    Player player(options_for(match.turn.team));
    // The match plays on the player's devices while its turn lasts, as the
    // app's match does.
    auto live = std::make_unique<Rehearsal>(match.moment());
    const std::uint32_t turn_start = live->state().data.frame.frame;
    Hands idle({}, {});
    bool thought = false;
    bool played = false;
    for (std::int32_t frame = 0; frame < MOST_FRAMES && !played; ++frame) {
        wh::controls::MatchInput input = live->moment().input;
        REQUIRE(player.act(live->moment(), input));
        // The app's frames come at the game's pace, a thought's in a few
        // seconds; here the match waits for it.
        for (std::int64_t spin = 0; spin < MOST_SPINS && player.thinking(); ++spin) {
            thought = true;
            static_cast<void>(player.act(live->moment(), input));
        }

        played = player.thought() != nullptr;
        live->frame(idle);
    }

    CHECK(thought);
    REQUIRE(played);
    CHECK_FALSE(player.thought()->plan.steps.empty());
    CHECK_FALSE(player.thinking());
    CHECK(player.start_step() == turn_start + TEST_THINK_STEPS);

    // The hands wait for that step: until it the match is as idle hands
    // leave it.
    auto idle_match = std::make_unique<Rehearsal>(match.moment());
    idle_match->frame(idle);
    while (live->state().data.frame.frame < player.start_step()) {
        wh::controls::MatchInput input = live->moment().input;
        REQUIRE(player.act(live->moment(), input));
        live->frame(idle);
        idle_match->frame(idle);
        REQUIRE(wh::sim::match_checksum(live->state()) == wh::sim::match_checksum(idle_match->state()));
    }
}

TEST_CASE("a network match as the player foresaw it is played by the plan it thought of", "[player]") {
    ReadyPlayer ready(true);
    ready.idle_until(ready.player.start_step());
    ready.act(ready.live->state());
    CHECK(ready.player.rethinks() == 0);
    CHECK(ready.player.thought() != nullptr);
}

TEST_CASE("a plan that comes late to a network match still as the player foresaw it is played", "[player]") {
    ReadyPlayer ready(true);
    ready.idle_until(ready.player.start_step() + (2 * MOST_MISSED_STEPS));
    ready.act(ready.live->state());
    CHECK(ready.player.rethinks() == 0);
    CHECK_FALSE(ready.player.thinking());
    CHECK(ready.player.thought() != nullptr);
}

TEST_CASE("a network match that isn't as the player foresaw makes it think again, twice at most", "[player]") {
    ReadyPlayer ready(true);
    const std::uint32_t enemy = ready.match.turn.team == 1 ? 2 : 1;
    for (std::int32_t again = 1; again <= MOST_RETHINKS + 1; ++again) {
        const std::uint32_t due = ready.player.start_step();
        ready.idle_until(due);
        // An enemy worm lost health the player couldn't know of.
        auto changed = std::make_unique<wh::sim::MatchState>(ready.live->state());
        changed->data.teams.teams.at(enemy - 1).worms.at(0).health -= again;
        ready.act(*changed);
        CHECK(ready.player.rethinks() == std::min(again, MOST_RETHINKS));
        if (again <= MOST_RETHINKS) {
            // Its hands wait for the new thought.
            CHECK(ready.player.thinking());
            CHECK(ready.player.thought() == nullptr);
            CHECK(ready.player.start_step() == due + TEST_THINK_STEPS);
        } else {
            // Then it plays the plan it has.
            CHECK_FALSE(ready.player.thinking());
            CHECK(ready.player.thought() != nullptr);
        }

        for (std::int64_t spin = 0; spin < MOST_SPINS && ready.player.thinking(); ++spin) {
            ready.act(ready.live->state());
        }
    }
}

TEST_CASE("hands kept from a network match's turn think it again, and an offline match's play on", "[player]") {
    const bool online = GENERATE(true, false);
    ReadyPlayer ready(online);
    ready.idle_until(ready.player.start_step());
    ready.act(ready.live->state());
    CHECK(ready.player.rethinks() == 0);
    ready.idle_until(ready.player.start_step() + MOST_MISSED_STEPS + 1);
    ready.act(ready.live->state());
    CHECK(ready.player.rethinks() == (online ? 1 : 0));
    CHECK(ready.player.thinking() == online);
}

TEST_CASE("the player drops the turn it sat out once another starts, and thinks the next it comes back to",
          "[player]") {
    ReadyPlayer ready(true);
    // The same turn still goes on: the thought stays.
    ready.player.sit_out(ready.live->state());
    CHECK(ready.player.thought() != nullptr);

    auto between = std::make_unique<wh::sim::MatchState>(ready.live->state());
    between->objects.get<wh::sim::Manager>(between->objects.root()).turn.team = 0;
    REQUIRE(turn_of(*between).team == 0);
    ready.player.sit_out(*between);
    CHECK(ready.player.thought() == nullptr);

    ready.act(ready.live->state());
    CHECK(ready.player.thinking());
}

TEST_CASE("the keys a turn cut short held down are up as the next begins, and between turns", "[player]") {
    ReadyPlayer ready(true);
    wh::controls::Devices& devices = ready.player.devices();
    const auto hold = [&devices] {
        static_cast<void>(devices.apply(wh::controls::KeyEvent{.key = wh::controls::Key::LEFT, .down = true}));
        REQUIRE(devices.down(wh::controls::Key::LEFT));
    };
    auto between = std::make_unique<wh::sim::MatchState>(ready.live->state());
    between->objects.get<wh::sim::Manager>(between->objects.root()).turn.team = 0;

    hold();
    ready.player.sit_out(*between);
    CHECK_FALSE(devices.down(wh::controls::Key::LEFT));

    hold();
    ready.act(ready.live->state());
    CHECK_FALSE(devices.down(wh::controls::Key::LEFT));
}

TEST_CASE("a player dropped while it thinks stops thinking", "[player]") {
    const testing::BotMatch match;
    auto player = std::make_unique<Player>(
        PlayerOptions{.teams = {true, true, false, false, false, false}, .think_frames = DEFAULT_THINK_FRAMES * 100});
    wh::controls::MatchInput input = match.moment().input;
    REQUIRE(player->act(match.moment(), input));
    CHECK(player->thinking());
    player.reset();
    SUCCEED("the thought stopped at its next plan");
}

TEST_CASE("a team is after the worm that hurt it last, but not after itself", "[player]") {
    const testing::BotMatch match;
    // It plays neither team, so it only watches.
    Player player(PlayerOptions{});
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    wh::controls::MatchInput input = match.moment().input;
    // The match's turn goes to `turn`, its team having lost `lost` health
    // since the turn before.
    const auto turn_starts = [&](Turn turn, std::int32_t lost) {
        auto& manager = state->objects.get<wh::sim::Manager>(state->objects.root());
        manager.turn.team = turn.team;
        manager.turn.worm = turn.worm;
        state->data.teams.teams.at(turn.team - 1).worms[0].health -= lost;
        CHECK_FALSE(player.act({.state = *state, .input = input, .devices = match.devices}, input));
    };

    turn_starts({.team = 1, .worm = 2}, 0);
    CHECK(player.grudge(2).team == 0);
    turn_starts({.team = 2, .worm = 1}, 10);
    CHECK(player.grudge(2).team == 1);
    CHECK(player.grudge(2).worm == 2);
    CHECK(player.grudge(1).team == 0);

    // Hurt in its own turn, team 2 is still after the worm of team 1.
    turn_starts({.team = 1, .worm = 1}, 0);
    state->data.teams.teams[1].worms[0].health += 5;
    turn_starts({.team = 2, .worm = 2}, 0);
    state->data.teams.teams[1].worms[0].health -= 5;
    turn_starts({.team = 1, .worm = 2}, 0);
    CHECK(player.grudge(2).worm == 2);
    // Neither team hurt the other in its last turn: team 1 did once before.
    CHECK(player.lull(1).turns == 1);
    CHECK(player.lull(2).turns == 2);
}
