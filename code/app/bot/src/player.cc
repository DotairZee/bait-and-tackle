// SPDX-License-Identifier: GPL-3.0-or-later
// The bot as a player in the app's match.
#include <wh/bot/player.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/controls/events/mouse_button.hh>
#include <wh/controls/events/pointer_button_event.hh>
#include <wh/match_engine/timing_phase.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>
#include <wh/utils/background.hh>

#include <algorithm>
#include <atomic>
#include <chrono>  // NOLINT: a thought is timed by the clock on the wall
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <thread>  // NOLINT: a thought rehearses its plans on as many threads as the machine has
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

// The worms as they stand, for a network match's bot to compare: each
// one's place and health, every slot of every team in turn.
std::vector<std::int32_t> worms_as_they_stand(const sim::MatchState& state) {
    std::vector<std::int32_t> worms;
    const auto teams = static_cast<std::uint32_t>(MOST_TEAMS);
    for (std::uint32_t team = 1; team <= teams; ++team) {
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            if (const sim::Worm* const worm = worm_of(state, team, slot)) {
                const Place place = place_of(*worm);
                worms.insert(worms.end(), {static_cast<std::int32_t>(team), static_cast<std::int32_t>(slot), place.x,
                                           place.y, health_of(state, team, slot)});
            }
        }
    }

    return worms;
}

// The time `state`'s turn has left.
std::int32_t turn_left_ms(const sim::MatchState& state) {
    return state.objects.get<sim::Manager>(state.objects.root()).turn.turn_time_left_ms;
}

// Every key and button the hands hold comes up; Escape is the player's own.
void let_go(controls::Devices& devices) {
    for (std::size_t index = 0; index < controls::KEY_COUNT; ++index) {
        const auto key = static_cast<Key>(index);
        if (key != Key::ESCAPE && devices.down(key)) {
            static_cast<void>(devices.apply(controls::KeyEvent{.key = key, .down = false}));
        }
    }

    for (const auto button : {controls::MouseButton::LEFT, controls::MouseButton::RIGHT}) {
        if (devices.down(button)) {
            static_cast<void>(devices.apply(controls::PointerButtonEvent{.button = button, .down = false}));
        }
    }
}

}  // namespace

// The match as the thought started, which the thought reads while the app's
// match goes on, and what comes of it.
struct Player::Thinking {
    struct Result {
        Thought thought;
        std::vector<std::int32_t> foreseen;
    };

    sim::MatchState state;
    controls::MatchInput input;
    controls::Devices devices;
    std::uint64_t now_ms = 0;
    match_engine::TimingPhase timing;
    bool online = false;
    std::uint32_t luck = 0;
    std::atomic<bool> stop{false};
    // Last, so that its thread has ended before what it reads goes.
    std::optional<utils::Background<Result>> result;

    [[nodiscard]] Moment moment() const {
        return {.state = state,
                .input = input,
                .devices = devices,
                .now_ms = now_ms,
                .timing = timing,
                .online = online,
                .luck = luck};
    }

    [[nodiscard]] bool ready() const { return result && result->done(); }
};

Player::Player(const PlayerOptions& options) : options_(options) {}

// The threads still going end first: a thought told to stop does so soon.
Player::~Player() { stop_thinking(); }

bool Player::plays(std::uint32_t team) const {
    return team >= 1 && team <= options_.teams.size() && options_.teams.at(team - 1);
}

void Player::stop_thinking() {
    std::erase_if(let_go_, [](const std::unique_ptr<Thinking>& thinking) { return thinking->ready(); });
    if (thinking_) {
        thinking_->stop = true;
        let_go_.push_back(std::move(thinking_));
    }
}

void Player::start_thinking(const Moment& now, const Turn& turn) {
    turn_ = turn;
    // The turn's luck, its own: drawn from the step and the team.
    const std::uint32_t luck = options_.foresees ? 0 : luck_after(now.state.data.frame.frame, turn.team);
    // Built in place: a match's state is too big for the stack.
    thinking_ = std::make_unique<Thinking>(now.state, now.input, devices_, now.now_ms, now.timing, now.online, luck);
    start_step_ = now.state.data.frame.frame + options_.think_steps;
    const ThinkOptions think{.most_frames = options_.think_frames,
                             .stop = &thinking_->stop,
                             .taste = {.difficulty = options_.difficulties.at(turn.team - 1),
                                       .personality = options_.personalities.at(turn.team - 1),
                                       .grudge = grudges_.at(turn.team - 1),
                                       .lull = lulls_.of(turn.team)},
                             .rope = options_.rope,
                             .misses = options_.misses,
                             .paced = options_.paced,
                             .rules = rules_of(options_.rules)};
    const std::size_t workers =
        options_.workers != 0
            ? options_.workers
            : std::clamp<std::size_t>(std::max(std::thread::hardware_concurrency(), 2U) - 1, 1, MOST_WORKERS);
    thinking_->result.emplace(
        [thinking = thinking_.get(), turn, think, steps = options_.think_steps, timed = options_.timed, workers] {
            const WallClock clock(static_cast<std::int64_t>(steps > STOP_MARGIN_STEPS ? steps - STOP_MARGIN_STEPS : 0) *
                                  static_cast<std::int64_t>(FRAME_MS));
            // The match as the hands will find it.
            auto ahead = std::make_unique<Rehearsal>(thinking->moment());
            Hands idle({}, turn);
            for (std::uint32_t step = 0; step < steps && !thinking->stop; ++step) {
                ahead->frame(idle);
            }

            // The copy ahead has its luck already; the thought guesses
            // again, with luck of its own.
            Moment from = ahead->moment();
            from.luck = thinking->luck == 0 ? 0 : luck_after(thinking->luck, 1);
            ThinkOptions options = think;
            options.clock = timed ? &clock : nullptr;
            options.workers = workers;
            std::vector<std::int32_t> foreseen = worms_as_they_stand(from.state);
            return Thinking::Result{.thought = bot::think(from, turn, options), .foreseen = std::move(foreseen)};
        });
}

bool Player::thinks_again(const Moment& now) const {
    if (!now.online || rethinks_ >= MOST_RETHINKS || !playing_ || playing_->done()) {
        return false;
    }

    // Hands that start late, as on a slow machine, still have a good plan
    // while the worms stand where it was made for.
    const bool holds = moved_at_ ? now.state.data.frame.frame - *moved_at_ <= MOST_MISSED_STEPS
                                 : worms_as_they_stand(now.state) == foreseen_;
    const std::int64_t thinking_ms =
        static_cast<std::int64_t>(options_.think_steps) * static_cast<std::int64_t>(FRAME_MS);
    return !holds && turn_left_ms(now.state) >= thinking_ms + RETHINK_PLAY_MS;
}

void Player::sit_out(const sim::MatchState& state) {
    const Turn turn = turn_of(state);
    if (turn.team != 0 && turn.team != before_.team) {
        note_grudges(state, turn);
    }

    if (turn.team != last_team_) {
        last_team_ = 0;
        playing_.reset();
        let_go(devices_);
        stop_thinking();
    }
}

void Player::note_grudges(const sim::MatchState& state, Turn turn) {
    std::vector<std::int32_t> health = healths(state);
    for (std::size_t team = 0; team < health.size() && team < health_before_.size() && team < grudges_.size(); ++team) {
        // An ally's miss is no grudge.
        if (health[team] < health_before_[team] &&
            !same_side(state, before_.team, static_cast<std::uint32_t>(team + 1))) {
            grudges_.at(team) = before_;
        }
    }

    lulls_.note(state, turn);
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
        rethinks_ = 0;
        playing_.reset();
        // A turn cut short, as by a worm hurt on its way to cover, leaves its
        // keys down: the next turn's worm would walk by them while the bot
        // thinks.
        let_go(devices_);
        stop_thinking();
        if (turn.team != 0) {
            note_grudges(now.state, turn);
        }

        if (plays(turn.team)) {
            start_thinking(now, turn);
        }
    }

    if (!plays(turn.team)) {
        return false;
    }

    const std::uint32_t step = now.state.data.frame.frame;
    if (thinking_ && step + STOP_MARGIN_STEPS >= start_step_) {
        thinking_->stop = true;
    }

    if (thinking_ && thinking_->ready()) {
        Thinking::Result result = thinking_->result->take();
        thinking_.reset();
        thought_ = std::move(result.thought);
        foreseen_ = std::move(result.foreseen);
        playing_.emplace(thought_.plan, turn_);
        moved_at_.reset();
    }

    if (playing_ && step >= start_step_ && moved_at_ != step) {
        if (thinks_again(now)) {
            // The hands let every key go for the new thought.
            ++rethinks_;
            playing_.reset();
            let_go(devices_);
            start_thinking(now, turn);
            return true;
        }

        moved_at_ = step;
        playing_->act(now.state, input, devices_);
    }

    return true;
}

}  // namespace wh::bot
