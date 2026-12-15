// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot's turns on the Ninja Rope, built a move at a time.
#include <wh/bot/rope_search.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/match_facts.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

// The frames a worm let go of the rope may take to stand.
constexpr std::int32_t LANDING_MOST = 150;
// A turn's time beyond this is a turn with no time limit: the scheme's
// "infinite" time starts the clock at more than 18 hours.
constexpr std::int32_t UNLIMITED_MS = 3'600'000;
// The frames kept back from a timed turn for letting go.
constexpr std::int32_t END_MARGIN = 20;
// How a rope turn part played is counted, before it is let go and judged:
// what the enemy lost as judge_turn() counts it, each pixel an enemy worm
// was knocked (up to KNOCK_MOST a worm), less how far the worm hangs from
// the nearest enemy and what its own team lost.
constexpr std::int64_t HIT_POINT = 10;
constexpr std::int64_t HIT_KILLED = 400;
constexpr std::int64_t KNOCK_POINT = 2;
constexpr std::int32_t KNOCK_MOST = 200;
constexpr std::int64_t NEAR_DIVISOR = 4;
constexpr std::int64_t DROWNED = 5000;
// Two rope turns kept after a move never leave the worm in the same square
// of this many pixels on a rope as long and as steep: the beam keeps ways
// that differ.
constexpr std::int32_t SQUARE = 12;
// The rope's angles counted the same, of a turn of 0x10000.
constexpr std::int32_t ANGLE_SPAN = 0x800;

// A worm of the match, as the turn started.
struct WormAt {
    std::uint32_t team = 0;
    std::uint32_t slot = 0;
    Place at;
};

std::vector<WormAt> worms_of(const sim::MatchState& state) {
    std::vector<WormAt> worms;
    for (const auto& node : state.objects) {
        if (const auto* worm = std::get_if<sim::Worm>(&node.kind); worm != nullptr && !node.removed) {
            worms.push_back({.team = worm->block.team, .slot = worm->block.slot, .at = place_of(*worm)});
        }
    }

    return worms;
}

// A rope turn part played: the copy of the match where it left off, its
// steps, its moves' names and how it counts.
struct Part {
    std::unique_ptr<Rehearsal> copy;
    std::vector<Step> steps;
    std::vector<std::string> moves;
    std::int32_t frames = 0;
    std::int64_t value = 0;
};

class RopeSearch {
public:
    RopeSearch(const Moment& from, Turn turn, const RopeOptions& options)
        : from_(from)
        , turn_(turn)
        , options_(options)
        , left_(options.most_frames)
        , before_(before_of(from.state, Weapon::NINJA_ROPE))
        , health_(healths(from.state))
        , alive_(alive_worms(from.state))
        , worms_(worms_of(from.state)) {
        const std::int32_t time_ms =
            from.state.objects.get<sim::Manager>(from.state.objects.root()).turn.turn_time_left_ms;
        most_frames_ = std::min(ROPE_MOST_FRAMES, (time_ms / static_cast<std::int32_t>(FRAME_MS)) - END_MARGIN);
        unlimited_ = time_ms > UNLIMITED_MS;
    }

    [[nodiscard]] bool spent() const { return left_ <= 0 || (options_.stop != nullptr && options_.stop->load()); }

    RopeTurns run() {
        std::vector<Part> beam;
        for (const RopeAim at : rope_aims()) {
            if (spent()) {
                break;
            }

            Part part{.copy = std::make_unique<Rehearsal>(from_),
                      .steps = rope_throw(at),
                      .moves = {std::format("rope {} {:+}°", way_name(at.way), at.degrees)},
                      .frames = 0,
                      .value = 0};
            if (play(part, part.steps)) {
                beam.push_back(std::move(part));
            }
        }

        const std::vector<Plan> moves = rope_moves();
        while (!beam.empty()) {
            beam = kept(std::move(beam));
            for (std::size_t index = 0; index < beam.size() && index < ROPE_ENDED_EACH_MOVE && !spent(); ++index) {
                end(beam[index]);
            }

            std::vector<Part> next;
            for (const Part& part : beam) {
                if (part.frames + ROPE_MOVE_FRAMES > most_frames_) {
                    continue;
                }

                for (const Plan& move : moves) {
                    if (spent()) {
                        break;
                    }

                    Part on{.copy = std::make_unique<Rehearsal>(part.copy->moment()),
                            .steps = part.steps,
                            .moves = part.moves,
                            .frames = part.frames,
                            .value = 0};
                    if (play(on, move.steps)) {
                        on.steps.insert(on.steps.end(), move.steps.begin(), move.steps.end());
                        on.moves.push_back(move.words);
                        next.push_back(std::move(on));
                    }
                }
            }

            beam = std::move(next);
        }

        RopeTurns turns{.plans = {}, .tried = tried_, .frames = frames_};
        for (auto& [value, plan] : best_) {
            turns.plans.push_back(std::move(plan));
        }

        return turns;
    }

private:
    // `steps` played on in `part`'s copy until the hands rest; whether the
    // worm still hangs on the rope in its own turn, counted.
    bool play(Part& part, const std::vector<Step>& steps) {
        Hands hands({.steps = steps, .words = {}}, turn_);
        std::int32_t frames = 0;
        while (frames < MOST_REHEARSAL_FRAMES) {
            part.copy->frame(hands);
            ++frames;
            if (hands.idle() || hands.stopped()) {
                break;
            }
        }

        ++tried_;
        frames_ += frames;
        left_ -= frames;
        part.frames += frames;
        const sim::MatchState& state = part.copy->state();
        if (hands.stopped() || !hands.idle() || playing_team(state) != turn_.team ||
            state_of(state, turn_.team, turn_.worm) != WormState::NINJA_ROPE) {
            return false;
        }

        part.value = value_of(state);
        return true;
    }

    // How a part played counts, before its end.
    [[nodiscard]] std::int64_t value_of(const sim::MatchState& state) const {
        std::int64_t value = 0;
        const std::vector<std::int32_t> health = healths(state);
        const std::vector<std::int32_t> alive = alive_worms(state);
        for (std::size_t index = 0; index < health.size() && index < health_.size(); ++index) {
            const std::int64_t lost = health_[index] - health[index];
            const std::int64_t killed = alive_.at(index) - alive.at(index);
            value += index + 1 == turn_.team ? -(OWN_POINT * lost) - (OWN_KILLED * killed)
                                             : (HIT_POINT * lost) + (HIT_KILLED * killed);
        }

        const sim::Worm* const worm = worm_of(state, turn_.team, turn_.worm);
        if (worm == nullptr) {
            return value - DROWNED;
        }

        const Place at = place_of(*worm);
        std::int32_t nearest_away = 0;
        for (const WormAt& other : worms_) {
            if (other.team == turn_.team) {
                continue;
            }

            const sim::Worm* const now = worm_of(state, other.team, other.slot);
            if (now == nullptr || health_of(state, other.team, other.slot) <= 0) {
                continue;
            }

            const Place there = place_of(*now);
            value += KNOCK_POINT * std::min(distance(other.at, there), KNOCK_MOST);
            const std::int32_t away = distance(at, there);
            nearest_away = nearest_away == 0 ? away : std::min(nearest_away, away);
        }

        return value - (nearest_away / NEAR_DIVISOR);
    }

    // The best ROPE_BEAM parts, no two leaving the worm in the same square.
    [[nodiscard]] std::vector<Part> kept(std::vector<Part>&& parts) const {
        std::vector<Part> all = std::move(parts);
        std::ranges::stable_sort(all, [](const Part& one, const Part& other) { return one.value > other.value; });
        std::vector<Part> best;
        std::set<std::array<std::int32_t, 4>> squares;
        for (Part& part : all) {
            if (best.size() >= ROPE_BEAM) {
                break;
            }

            const sim::Worm* const worm = worm_of(part.copy->state(), turn_.team, turn_.worm);
            const Place at = worm != nullptr ? place_of(*worm) : Place{};
            // Where the worm hangs, and how long and which way its rope
            // runs: ropes just caught leave the worm where it stood.
            const std::int32_t reach = worm != nullptr ? worm->block.rope_reach / SQUARE : 0;
            const std::int32_t angle = worm != nullptr ? worm->block.rope_angle / ANGLE_SPAN : 0;
            if (squares.insert({at.x / SQUARE, at.y / SQUARE, reach, angle}).second) {
                best.push_back(std::move(part));
            }
        }

        return best;
    }

    // `part` let go and played on to the next turn, judged as any turn. A
    // turn with no time limit that its end does not end is left out: the
    // match would wait on the worm.
    void end(const Part& part) {
        const RopeEnd ending = rope_end(part.copy->moment(), turn_);
        frames_ += ending.frames;
        left_ -= ending.frames;
        if (!ending.ends_turn && unlimited_) {
            return;
        }

        const Rehearsed done = rehearse(part.copy->moment(), {.steps = ending.steps, .words = {}}, turn_);
        ++tried_;
        frames_ += done.frames;
        left_ -= std::max<std::int64_t>(done.frames, 1);
        if (done.stopped) {
            return;
        }

        Plan plan{.steps = part.steps, .words = words_of(part.moves)};
        plan.steps.insert(plan.steps.end(), ending.steps.begin(), ending.steps.end());
        plan.words += ending.steps.size() > 1 ? ", let go, then skip" : ", let go";
        best_.emplace_back(judge_turn(Weapon::NINJA_ROPE, before_, done.rehearsal->state(), turn_, options_.judging),
                           std::move(plan));
        std::ranges::stable_sort(best_, [](const auto& one, const auto& other) { return one.first > other.first; });
        if (best_.size() > ROPE_BEST) {
            best_.resize(ROPE_BEST);
        }
    }

    // The moves' names, a run of the same move named once with its count.
    [[nodiscard]] static std::string words_of(const std::vector<std::string>& moves) {
        std::string words;
        for (std::size_t index = 0; index < moves.size();) {
            std::size_t run = 1;
            while (index + run < moves.size() && moves[index + run] == moves[index]) {
                ++run;
            }

            words += std::format("{}{}{}", words.empty() ? "" : ", ", moves[index],
                                 run > 1 ? std::format(" ×{}", run) : std::string{});
            index += run;
        }

        return words;
    }

    const Moment& from_;
    Turn turn_;
    RopeOptions options_;
    std::int64_t left_ = 0;
    std::int32_t most_frames_ = 0;
    bool unlimited_ = false;
    Before before_;
    std::vector<std::int32_t> health_;
    std::vector<std::int32_t> alive_;
    std::vector<WormAt> worms_;
    std::size_t tried_ = 0;
    std::int64_t frames_ = 0;
    std::vector<std::pair<std::int64_t, Plan>> best_;
};

}  // namespace

std::vector<Plan> rope_moves() {
    std::vector<Plan> moves;
    for (const Key way : {Key::LEFT, Key::RIGHT}) {
        const std::string_view name = way == Key::LEFT ? "left" : "right";
        moves.push_back({.steps = {hold(way, ROPE_MOVE_FRAMES)}, .words = std::format("swing {}", name)});
        for (const Key wind : {Key::UP, Key::DOWN}) {
            moves.push_back(
                {.steps = {{.what = Do::HOLD_TWO, .key = way, .a = ROPE_MOVE_FRAMES, .other = wind}},
                 .words = std::format("swing {} {}", name, wind == Key::UP ? "winding in" : "letting out")});
        }
    }

    moves.push_back({.steps = {hold(Key::UP, ROPE_MOVE_FRAMES)}, .words = "wind in"});
    moves.push_back({.steps = {hold(Key::DOWN, ROPE_MOVE_FRAMES)}, .words = "let out"});
    moves.push_back({.steps = {wait(ROPE_MOVE_FRAMES)}, .words = "hang"});
    return moves;
}

RopeEnd rope_end(const Moment& from, Turn turn) {
    RopeEnd end;
    Rehearsal copy(from);
    const auto over = [&copy, turn] { return playing_team(copy.state()) != turn.team || round_over(copy.state()); };

    // On the rope the fire key and the jump key swap, as in every state
    // that keeps control of a weapon in use: the Space bar lets go.
    if (state_of(from.state, turn.team, turn.worm) == WormState::NINJA_ROPE) {
        end.steps.push_back(tap(Key::SPACE));
        Hands hands({.steps = end.steps, .words = {}}, turn);
        while (!hands.idle() && end.frames < MOST_REHEARSAL_FRAMES) {
            copy.frame(hands);
            ++end.frames;
        }
    }

    Hands rest({}, turn);
    std::int32_t waited = 0;
    while (!over() && state_of(copy.state(), turn.team, turn.worm) != WormState::IDLE && waited < LANDING_MOST) {
        copy.frame(rest);
        ++end.frames;
        ++waited;
    }

    if (over()) {
        end.ends_turn = true;
        return end;
    }

    if (state_of(copy.state(), turn.team, turn.worm) == WormState::IDLE &&
        can_choose(copy.state(), turn.team, Weapon::SKIP_GO)) {
        // A wait of n frames lets the next step act on the frame after n + 1.
        if (waited > 0) {
            end.steps.push_back(wait(waited - 1));
        }

        end.steps.insert(end.steps.end(), {wait(KEY_GAP * 3), select(Weapon::SKIP_GO), wait(KEY_GAP * 2),
                                           tap(Key::SPACE), wait(KEY_GAP * 2)});
        end.ends_turn = true;
    }

    return end;
}

RopeTurns rope_turns(const Moment& from, Turn turn, const RopeOptions& options) {
    if (!can_choose(from.state, turn.team, Weapon::NINJA_ROPE)) {
        return {};
    }

    return RopeSearch(from, turn, options).run();
}

}  // namespace wh::bot
