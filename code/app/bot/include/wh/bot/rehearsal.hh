// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot::Rehearsal -- a copy of the match that plays on, frame by frame,
// with the keys a plan's hands press, as the app's match plays a frame: the
// hands' keys, the input's own frame, a tick of the display, an engine frame.
// The hands read the copy as they read the match, so a rehearsal and the
// match press the same keys from the same state and play the same steps.
#pragma once

#include <wh/bot/hands.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/match_engine/engine.hh>
#include <wh/match_engine/timing_phase.hh>
#include <wh/sim/command.hh>
#include <wh/sim/match/placement.hh>
#include <wh/sim/state/local_input.hh>
#include <wh/sim/state/match_state.hh>

#include <cstdint>
#include <string>
#include <vector>

namespace wh::bot {

// A frame of the game: 50 a second.
inline constexpr std::uint64_t FRAME_MS = 20;
// How long a rehearsal plays at most: a rope's whole turn, its retreat and
// what falls after, until the next turn starts.
inline constexpr std::int32_t MOST_REHEARSAL_FRAMES = 6000;
// How long a rehearsal of the round's last turn plays on for its end to
// count the dead, at most.
inline constexpr std::int32_t ROUND_END_FRAMES = 1500;

// The match a machine plays, as it stands after the frame the app last gave
// it at `now_ms`: what a rehearsal copies.
struct Moment {
    const sim::MatchState& state;
    const controls::MatchInput& input;
    const controls::Devices& devices;
    std::uint64_t now_ms = 0;
    // Where the engine's timing report stands.
    match_engine::TimingPhase timing{};
    // The match runs over a network.
    bool online = false;
};

class Rehearsal final : public match_engine::LiveInput {
public:
    explicit Rehearsal(const Moment& from);

    std::vector<sim::Command> produce(const sim::MatchState& match) override;
    sim::LocalInput keys(const sim::MatchState& match) override;
    std::vector<sim::PlacementProbe> probes() override;

    // A frame as the app's match runs one at its own pace: the hands' keys,
    // the input's own frame (the cursor follows the pointer there), a tick of
    // the display, then an engine frame. Once the turn's instant replay is
    // asked for, the hands let go, as the match's do.
    void frame(Hands& hands);

    [[nodiscard]] const sim::MatchState& state() const { return engine_.match(); }

    // The copy as it stands, for another rehearsal to copy: a match played
    // on rehearsals alone.
    [[nodiscard]] Moment moment() const;

    // The round goes on: its end has not begun.
    [[nodiscard]] bool playing() const;

    // The ids of the last step's commands.
    [[nodiscard]] const std::string& last_step() const { return last_step_; }

private:
    std::string last_step_;
    // The session's peers over a network; none offline.
    sim::SessionPeers peers_;
    bool let_go_ = false;
    bool online_ = false;
    controls::MatchInput input_;
    controls::Devices devices_;
    std::uint64_t now_ms_ = 0;
    match_engine::Engine engine_;
};

}  // namespace wh::bot
