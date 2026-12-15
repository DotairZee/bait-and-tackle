// SPDX-License-Identifier: GPL-3.0-or-later
// A copy of the match that plays on with a plan's keys.
#include <wh/bot/rehearsal.hh>

#include <wh/bot/match_facts.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/match_engine/engine_options.hh>
#include <wh/match_engine/round_end.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <utility>
#include <vector>

namespace wh::bot {

namespace {

// The app's match reads its timing report's clock in 64ths of a second.
constexpr std::uint64_t CLOCK_TICKS_A_SECOND = 64;
constexpr std::uint64_t MS_A_SECOND = 1000;
// A frame's share of a step as the app's match gives it at its own pace,
// 16.16.
constexpr std::int32_t ONE_FRAME_ELAPSED = 0x10000;

}  // namespace

Rehearsal::Rehearsal(const Moment& from)
    : online_(from.online)
    , input_(from.input)
    , devices_(from.devices)
    , now_ms_(from.now_ms)
    , engine_(wh::sim::MatchState(from.state), 0,
              {.clock = [this] { return now_ms_ * CLOCK_TICKS_A_SECOND / MS_A_SECOND; },
               .observer = &input_,
               .after_step =
                   [this](const wh::sim::MatchState& /*state*/, const wh::match_engine::TakenStep& taken) {
                       last_step_.clear();
                       for (const wh::sim::Command& command : taken.commands) {
                           last_step_ += std::format(" {}", std::to_underlying(command.id));
                       }
                   }}) {
    // Its timing reports go out in the same steps as the match's.
    engine_.set_timing_phase(from.timing);
    // A network match's copy sees its session's peers as they were, all
    // still playing, as its steps and their keys do over the network: so
    // its steps quit no team.
    if (from.state.setup.network) {
        const std::size_t count =
            std::min<std::size_t>(from.state.settings.participant_count, wh::sim::SessionPeers::SLOTS);
        for (std::size_t slot = 0; slot < count; ++slot) {
            peers_.present.at(slot) = true;
            peers_.playing.at(slot) = true;
        }

        engine_.set_live_peers(peers_);
    }
}

std::vector<wh::sim::Command> Rehearsal::produce(const wh::sim::MatchState& match) {
    return input_.produce(match, devices_);
}

wh::sim::LocalInput Rehearsal::keys(const wh::sim::MatchState& match) {
    wh::sim::LocalInput keys = input_.local_input(match, devices_);
    keys.peers = peers_;
    return keys;
}

std::vector<wh::sim::PlacementProbe> Rehearsal::probes() { return input_.take_probes(); }

void Rehearsal::frame(Hands& hands) {
    let_go_ = let_go_ || replay_due(engine_.match());
    if (!let_go_) {
        hands.act(engine_.match(), input_, devices_);
    }

    now_ms_ += FRAME_MS;
    input_.frame(
        engine_.match(), devices_,
        {.elapsed = ONE_FRAME_ELAPSED,
         // As the match's: it records the round, and over a
         // network an open chat line keeps no team's keys off.
         .records = true,
         .online = online_,
         .pan_threshold =
             devices_.steered() ? 0 : wh::controls::camera_unlock_threshold(wh::controls::DEFAULT_CAMERA_UNLOCK_SPEED),
         .phase = std::to_underlying(engine_.phase())});
    static_cast<void>(input_.take_chat());
    static_cast<void>(input_.take_local_actions());
    static_cast<void>(input_.take_cues());
    // A tick of the display, which the next step tells the manager of
    // (message PRESENTATION), then the frame's step.
    engine_.display_tick();
    const std::size_t taken = engine_.frame(*this);
    if (taken > 0) {
        // Each team's turn is played at its own player's keyboard, so a
        // copy of a network match plays on into another player's turn
        // (judging the enemy's reply): the turn takes the keyboard as it
        // starts, for the player whose it is as the input settles.
        if (const std::uint32_t team = turn_of(engine_.match()).team; team != 0) {
            input_.set_player(engine_.match().settings.roster.at(team - 1).player);
        }

        input_.settle(engine_.match(), devices_);
    }

    engine_.display_frame(static_cast<std::int32_t>(taken));
}

Moment Rehearsal::moment() const {
    return {.state = engine_.match(),
            .input = input_,
            .devices = devices_,
            .now_ms = now_ms_,
            .timing = engine_.timing_phase(),
            .online = online_};
}

bool Rehearsal::playing() const { return engine_.phase() == wh::match_engine::EnginePhase::PLAYING; }

}  // namespace wh::bot
