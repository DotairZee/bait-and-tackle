// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as a player in the app's match.
#include <wh/bot/player.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/match_engine/timing_phase.hh>
#include <wh/sim/state/match_state.hh>

#include <algorithm>
#include <chrono>  // NOLINT: the player looks whether its thought is ready, without waiting for it
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <thread>  // NOLINT: a thought rehearses its plans on the machine's threads
#include <utility>
#include <vector>

namespace wh::bot {

namespace {

// The clock on the wall, counting down from the time the thought has before
// the step its hands start at, as the app's frames come at the game's pace.
class WallClock final : public ThinkClock {
public:
    explicit WallClock(std::int64_t budget_ms) : budget_ms_(budget_ms) {}

    [[nodiscard]] std::int64_t ms_left() const override {
        const auto taken =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started_);
        return budget_ms_ - taken.count();
    }

private:
    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
    std::int64_t budget_ms_;
};

}  // namespace

// The match as the turn started, which the thought reads while the app's
// match goes on.
struct Player::Copy {
    sim::MatchState state;
    controls::MatchInput input;
    controls::Devices devices;
    std::uint64_t now_ms = 0;
    match_engine::TimingPhase timing;
    bool online = false;
    std::uint32_t luck = 0;

    [[nodiscard]] Moment moment() const {
        return {.state = state,
                .input = input,
                .devices = devices,
                .now_ms = now_ms,
                .timing = timing,
                .online = online,
                .luck = luck};
    }
};

Player::Player(const PlayerOptions& options) : options_(options) {}

Player::~Player() { stop_thinking(); }

bool Player::plays(std::uint32_t team) const {
    return team >= 1 && team <= options_.teams.size() && options_.teams.at(team - 1);
}

void Player::stop_thinking() {
    if (thinking_.valid()) {
        stop_ = true;
        thinking_.wait();
        static_cast<void>(thinking_.get());
    }

    stop_ = false;
    copy_.reset();
}

void Player::note_grudges(const sim::MatchState& state, Turn turn) {
    std::vector<std::int32_t> health = healths(state);
    for (std::size_t team = 0; team < health.size() && team < health_before_.size() && team < grudges_.size(); ++team) {
        if (health[team] < health_before_[team] && before_.team != team + 1) {
            grudges_.at(team) = before_;
        }
    }

    before_ = turn;
    health_before_ = std::move(health);
}

bool Player::act(const Moment& now, controls::MatchInput& input) {
    // Once the turn's instant replay is asked for the hands let go, and
    // while it plays the match shows the turn again, which is no new turn.
    const bool replay = replay_due(now.state);
    if (replay) {
        playing_.reset();
    }

    const Turn turn = replay ? Turn{} : turn_of(now.state);
    if (turn.team != last_team_) {
        last_team_ = turn.team;
        playing_.reset();
        stop_thinking();
        if (turn.team != 0) {
            note_grudges(now.state, turn);
        }

        if (plays(turn.team)) {
            turn_ = turn;
            // Built in place: a match's state is too big for the stack.
            // The turn's luck, its own: drawn from the step and the team.
            const std::uint32_t luck = options_.foresees ? 0 : luck_after(now.state.data.frame.frame, turn.team);
            copy_ = std::make_unique<Copy>(now.state, now.input, devices_, now.now_ms, now.timing, now.online, luck);
            start_step_ = now.state.data.frame.frame + options_.think_steps;
            const ThinkOptions think{.most_frames = options_.think_frames,
                                     .stop = &stop_,
                                     .taste = {.difficulty = options_.difficulties.at(turn.team - 1),
                                               .personality = options_.personalities.at(turn.team - 1),
                                               .grudge = grudges_.at(turn.team - 1)},
                                     .rope = options_.rope,
                                     .misses = options_.misses,
                                     .paced = options_.paced};
            const std::size_t workers =
                options_.workers != 0
                    ? options_.workers
                    : std::clamp<std::size_t>(std::max(std::thread::hardware_concurrency(), 2U) - 1, 1, MOST_WORKERS);
            thinking_ = std::async(std::launch::async, [copy = copy_.get(), turn, think, steps = options_.think_steps,
                                                        timed = options_.timed, workers] {
                const WallClock clock(
                    static_cast<std::int64_t>(steps > STOP_MARGIN_STEPS ? steps - STOP_MARGIN_STEPS : 0) *
                    static_cast<std::int64_t>(FRAME_MS));
                // The match as the hands will find it.
                auto ahead = std::make_unique<Rehearsal>(copy->moment());
                Hands idle({}, turn);
                for (std::uint32_t step = 0; step < steps; ++step) {
                    ahead->frame(idle);
                }

                // The copy ahead has its luck already; the thought guesses
                // again, with luck of its own.
                Moment from = ahead->moment();
                from.luck = copy->luck == 0 ? 0 : luck_after(copy->luck, 1);
                ThinkOptions options = think;
                options.clock = timed ? &clock : nullptr;
                options.workers = workers;
                return bot::think(from, turn, options);
            });
        }
    }

    if (!plays(turn.team)) {
        return false;
    }

    const std::uint32_t step = now.state.data.frame.frame;
    if (thinking_.valid() && step + STOP_MARGIN_STEPS >= start_step_) {
        stop_ = true;
    }

    if (thinking_.valid() && thinking_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        thought_ = thinking_.get();
        stop_ = false;
        copy_.reset();
        playing_.emplace(thought_.plan, turn_);
        moved_at_.reset();
    }

    if (playing_ && step >= start_step_ && moved_at_ != step) {
        moved_at_ = step;
        playing_->act(now.state, input, devices_);
    }

    return true;
}

}  // namespace wh::bot
