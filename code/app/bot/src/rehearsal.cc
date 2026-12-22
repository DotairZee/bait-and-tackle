// SPDX-License-Identifier: GPL-3.0-or-later
// A copy of the match that plays on with a plan's keys.
#include <wh/bot/rehearsal.hh>

#include <wh/bot/match_facts.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/match_engine/engine_options.hh>
#include <wh/match_engine/round_end.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/crate_kind.hh>
#include <wh/sim/state/match_setup.hh>
#include <wh/sim/state/weapon_def.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

// The app's match reads its timing report's clock in 64ths of a second.
constexpr std::uint64_t CLOCK_TICKS_A_SECOND = 64;
constexpr std::uint64_t MS_A_SECOND = 1000;
// A frame's share of a step as the app's match gives it at its own pace,
// 16.16.
constexpr std::int32_t ONE_FRAME_ELAPSED = 0x10000;

// The first and last utilities a crate holds.
constexpr std::int32_t FIRST_UTILITY = std::to_underlying(ids::Weapon::JET_PACK);
constexpr std::int32_t LAST_UTILITY = std::to_underlying(ids::Weapon::CRATE_SHOWER);

// A 32-bit mix of `value`, each bit of it moving about half of the result's.
constexpr std::uint32_t mixed(std::uint32_t value) {
    value ^= value >> 16U;
    value *= 0x7FEB352DU;
    value ^= value >> 15U;
    value *= 0x846CA68BU;
    value ^= value >> 16U;
    return value;
}

// Whether `team`'s Crate Spy shows what the crates hold.
bool spied(const sim::MatchState& state, std::uint32_t team) {
    if (team < 1 || team > state.data.teams.teams.size()) {
        return false;
    }

    const auto bit = static_cast<std::uint32_t>(sim::weapon_def(state.setup, ids::Weapon::CRATESPY).parameter) & 0x1FU;
    return (state.data.teams.teams[team - 1].flags & (1U << bit)) != 0;
}

// The match as `from` sees it (Moment::luck): with its luck, the copy's
// random generators are its own, and each utility crate not spied holds a
// utility drawn from it.
sim::MatchState seen(const Moment& from) {
    sim::MatchState state(from.state);
    if (from.luck == 0) {
        return state;
    }

    state.data.random.match_random = luck_after(from.luck, 1);
    state.data.random.secondary_random = luck_after(from.luck, 2);
    if (spied(state, turn_of(state).team)) {
        return state;
    }

    for (auto& node : state.objects) {
        if (auto* const crate = std::get_if<sim::Crate>(&node.kind);
            crate != nullptr && !node.removed && crate->block.contents.kind == sim::CrateKind::UTILITY) {
            const std::uint32_t pick = luck_after(from.luck, 3U + static_cast<std::uint32_t>(crate->block.handle_slot));
            crate->block.contents.weapon = static_cast<ids::Weapon>(
                FIRST_UTILITY +
                static_cast<std::int32_t>(pick % static_cast<std::uint32_t>(LAST_UTILITY - FIRST_UTILITY + 1)));
        }
    }

    return state;
}

}  // namespace

std::uint32_t luck_after(std::uint32_t luck, std::uint32_t draw) {
    const std::uint32_t next = mixed(luck + (draw * 0x9E3779B9U));
    return next == 0 ? 1 : next;
}

Rehearsal::Rehearsal(const Moment& from)
    : online_(from.online)
    , input_(from.input)
    , devices_(from.devices)
    , now_ms_(from.now_ms)
    , record_(from.record != nullptr ? std::optional(*from.record) : std::nullopt)
    , engine_(seen(from), 0,
              {.clock = [this] { return now_ms_ * CLOCK_TICKS_A_SECOND / MS_A_SECOND; },
               .observer = &listener_,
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

void Rehearsal::Listener::on_event(const wh::sim::MatchEvent& event) noexcept {
    owner_.input_.on_event(event);
    if (!owner_.record_) {
        return;
    }

    if (const auto* const used = std::get_if<wh::sim::WeaponUsed>(&event)) {
        owner_.told_.emplace_back(*used);
    } else if (const auto* const taken = std::get_if<wh::sim::CrateCollected>(&event)) {
        owner_.told_.emplace_back(*taken);
    }
}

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
    const WormState stood =
        record_ ? state_of(engine_.match(), record_->turn.team, record_->turn.worm) : WormState::IDLE;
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
    if (record_) {
        record_->watch(engine_.match(), stood, told_);
        told_.clear();
    }
}

Moment Rehearsal::moment() const {
    return {.state = engine_.match(),
            .input = input_,
            .devices = devices_,
            .now_ms = now_ms_,
            .timing = engine_.timing_phase(),
            .online = online_,
            .record = record()};
}

bool Rehearsal::playing() const { return engine_.phase() == wh::match_engine::EnginePhase::PLAYING; }

}  // namespace wh::bot
