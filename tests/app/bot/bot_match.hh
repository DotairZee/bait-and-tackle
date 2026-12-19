// SPDX-License-Identifier: GPL-3.0-or-later
// The match the bot's tests play: the test game folder's offline match of
// two teams of two worms (support/synthetic_match.hh), its keys read as the
// app's match reads a local player's, played on rehearsals alone until the
// first turn starts.
#pragma once

#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/actions/action_reader.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/profile/default_bindings.hh>

#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>

namespace wh::bot::testing {

// The app's match clock when the round starts, as the live engine's tests
// have it.
inline constexpr std::uint64_t START_MS = 5000;
// More than the frames a match takes to its first turn.
inline constexpr std::int32_t MOST_FRAMES_TO_TURN = 2000;

inline controls::MatchInput app_input() {
    controls::MatchInput input(controls::ActionReader(controls::EdgeModel::WA, controls::default_bindings()));
    input.set_own_panel(true);
    input.set_mouse_bound(true);
    return input;
}

struct BotMatch {
    explicit BotMatch(const wh::testing::SyntheticMatchOptions& options = {}) : synthetic(options) {
        live = std::make_unique<Rehearsal>(
            Moment{.state = synthetic.built->state, .input = input, .devices = devices, .now_ms = START_MS});
        Hands idle({}, {});
        for (std::int32_t frame = 0; frame < MOST_FRAMES_TO_TURN && playing_team(live->state()) == 0; ++frame) {
            live->frame(idle);
        }

        REQUIRE(playing_team(live->state()) != 0);
        turn = turn_of(live->state());
    }

    [[nodiscard]] Moment moment() const { return live->moment(); }

    wh::testing::SyntheticMatch synthetic;
    controls::MatchInput input = app_input();
    controls::Devices devices;
    std::unique_ptr<Rehearsal> live;
    Turn turn;
};

}  // namespace wh::bot::testing
