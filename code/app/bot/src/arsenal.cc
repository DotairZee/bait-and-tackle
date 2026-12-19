// SPDX-License-Identifier: GPL-3.0-or-later
// The bot's turn in a real match: every item tried coarsely, the best few
// tuned, within a budget of rehearsed frames.
#include <wh/bot/arsenal.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rope_search.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace wh::bot {

namespace {

// The plans kept to choose from, and the attacks kept for tuning, the best
// first.
constexpr std::size_t KEPT = 4;
// On Easy, the rough plans worth at least this share of the best's worth
// (a half) are the ones the turn may play.
constexpr std::int64_t EASY_SHARE = 2;
// On Easy, the share of the thought's frames the rough plans take: a half.
constexpr std::int64_t EASY_FRAMES = 2;
// Mixes the match's step into Easy's pick.
constexpr std::uint32_t EASY_MIX = 2'654'435'761U;
// How far a tuning step moves each kind of value.
constexpr std::array AIM_TUNING{-6, -3, 3, 6};    // degrees
constexpr std::array POWER_TUNING{-4, -2, 2, 4};  // frames of the fire key
constexpr std::array WALK_TUNING{-25, -10, 10, 25};
constexpr std::array WAIT_TUNING{-15, 15};
constexpr std::array POINT_TUNING{-20, -8, 8, 20};  // pixels
constexpr std::array FUSE_TUNING{-1, 1};
constexpr std::int32_t SHORTEST_FUSE = 1;
constexpr std::int32_t LONGEST_FUSE = 5;
// The walks tried before a shot and the retreats after it, in frames.
constexpr std::array WALKS_BEFORE{30, 80};
constexpr std::array RETREATS{40, 100};
// A plan's frames are at least one, so the budget always runs down.
constexpr std::int64_t LEAST_FRAMES = 1;
// Aiming: the share of the search's frames the flights take at most (a
// half); the nearest flights refined, and the rounds of refining each at
// most; a shot this near an enemy worm is on target; and the flights
// played out in full, the nearest first, those this near at most.
constexpr std::int64_t AIM_SHARE = 2;
constexpr std::size_t AIM_REFINED = 4;
constexpr std::int32_t AIM_ROUNDS = 8;
constexpr std::int32_t ON_TARGET = 10;
constexpr std::size_t AIM_PLAYED = 8;
constexpr std::int32_t NEAR_SHOT = 120;
// Where the luck is guessed (Moment::luck), each finalist is played with
// this many lucks at most, and judged by their mean.
constexpr std::uint32_t LUCK_GUESSES = 3;
// The draws of luck_after() the guesses take, past those the rehearsal
// itself takes.
constexpr std::uint32_t GUESS_DRAWS = 100;
// With a clock (ThinkOptions::clock): the time a thought keeps for its end,
// a share of what it had; the time it rehearses for before it trusts its
// pace; and the flights it keeps for a rescue.
constexpr std::int64_t END_SHARE = 8;
constexpr std::int64_t PACE_SAMPLE_MS = 100;
constexpr std::size_t RESCUE_FLIGHTS = 6;
// A worm that sees no enemy worm tries its moves first, with at most this
// share of the search's frames: a quarter.
constexpr std::int64_t MOVES_FIRST_SHARE = 4;
// A turn with no reasonable attack from where the worm stands: a plan that
// leaves it within STUCK_PIXELS of there costs STUCK_VALUE, as a player
// stuck in a pit climbs, ropes or teleports out rather than wait there
// turn after turn.
constexpr std::int32_t STUCK_PIXELS = 100;
constexpr std::int64_t STUCK_VALUE = 300;

// `work` for each of `count` items, on up to `workers` threads at once, its
// results in the items' order.
template <typename Result, typename Work>
std::vector<Result> in_parallel(std::size_t count, std::size_t workers, const Work& work) {
    std::vector<Result> results(count);
    if (workers <= 1 || count <= 1) {
        for (std::size_t index = 0; index < count; ++index) {
            results[index] = work(index);
        }

        return results;
    }

    std::atomic<std::size_t> next = 0;
    const auto run = [&] {
        for (std::size_t index = next++; index < count; index = next++) {
            results[index] = work(index);
        }
    };

    std::vector<std::future<void>> running;
    for (std::size_t worker = 1; worker < std::min(workers, count); ++worker) {
        running.push_back(std::async(std::launch::async, run));
    }

    run();
    for (std::future<void>& one : running) {
        one.get();
    }

    return results;
}

struct Candidate {
    Plan plan;
    Weapon weapon = Weapon::NONE;
    Use use = Use::IN_PLACE;
    bool moves = false;  // a turn that only moves the worm
};

struct Judged {
    Candidate candidate;
    std::int64_t value = 0;
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    bool tuned = false;       // its neighbours have been tried
    bool reasonable = false;  // a reasonable attack (judge.hh)
    std::int32_t closest = 0; // how near its shots came to an enemy worm
    std::int32_t moved = 0;   // how far the worm ended from where it stood
};

// A plan's steps as text, so a plan tried once is not tried again.
std::string key_of(const Plan& plan) {
    std::string key;
    for (const Step& step : plan.steps) {
        key += std::format("{}:{}:{}:{}:{}:{};", std::to_underlying(step.what), std::to_underlying(step.key), step.a,
                           step.b, std::to_underlying(step.weapon), std::to_underlying(step.other));
    }

    return key;
}

[[nodiscard]] bool is_arrow(Key key) { return key == Key::LEFT || key == Key::RIGHT; }

[[nodiscard]] std::int32_t digit_of(Key key) {
    for (std::size_t digit = 0; digit < DIGIT_KEYS.size(); ++digit) {
        if (DIGIT_KEYS[digit] == key) {
            return static_cast<std::int32_t>(digit);
        }
    }

    return -1;
}

// A copy of `plan` with step `index` given `step`, and words saying so.
Plan changed(const Plan& plan, std::size_t index, const Step& step, std::string_view words) {
    Plan other = plan;
    other.steps[index] = step;
    other.words += std::format("; {}", words);
    return other;
}

// The plans a step away from `plan`: each aim, power, walk, wait, fuse and
// point moved a little.
std::vector<Plan> neighbours(const Plan& plan) {
    std::vector<Plan> near;
    for (std::size_t index = 0; index < plan.steps.size(); ++index) {
        const Step& step = plan.steps[index];
        Step moved = step;
        switch (step.what) {
        case Do::AIM:
            for (const std::int32_t degrees : AIM_TUNING) {
                moved.a = step.a + (degrees * AIM_DEGREE);
                near.push_back(changed(plan, index, moved, std::format("aim {:+}°", degrees)));
            }

            break;
        case Do::HOLD:
            if (step.key == Key::SPACE) {
                for (const std::int32_t frames : POWER_TUNING) {
                    moved.a = std::max(step.a + frames, 1);
                    near.push_back(changed(plan, index, moved, std::format("power {:+}", frames)));
                }
            } else if (is_arrow(step.key)) {
                for (const std::int32_t frames : WALK_TUNING) {
                    moved.a = std::max(step.a + frames, 1);
                    near.push_back(changed(plan, index, moved, std::format("walk {:+}", frames)));
                }
            }

            break;
        case Do::WAIT:
            if (step.a > KEY_GAP * 4 && step.b != PACE_PAUSE) {
                for (const std::int32_t frames : WAIT_TUNING) {
                    moved.a = std::max(step.a + frames, 1);
                    near.push_back(changed(plan, index, moved, std::format("wait {:+}", frames)));
                }
            }

            break;
        case Do::TAP:
            if (const std::int32_t fuse = digit_of(step.key); fuse >= SHORTEST_FUSE) {
                for (const std::int32_t change : FUSE_TUNING) {
                    const std::int32_t other = fuse + change;
                    if (other >= SHORTEST_FUSE && other <= LONGEST_FUSE) {
                        moved.key = DIGIT_KEYS[static_cast<std::size_t>(other)];
                        near.push_back(changed(plan, index, moved, std::format("fuse {}", other)));
                    }
                }
            }

            break;
        case Do::POINT:
            for (const std::int32_t pixels : POINT_TUNING) {
                moved = step;
                moved.a = step.a + pixels;
                near.push_back(changed(plan, index, moved, std::format("point x {:+}", pixels)));
                moved = step;
                moved.b = step.b + pixels;
                near.push_back(changed(plan, index, moved, std::format("point y {:+}", pixels)));
            }

            break;
        case Do::SELECT:
        case Do::FACE:
        case Do::HOLD_TWO:
        case Do::KEYS:
        case Do::POINT_CRATE:
        case Do::CLICK:
        case Do::WAIT_STATE:
            break;
        }
    }

    return near;
}

// `plan` with a walk before it (after the item is chosen) and with a
// retreat after it, each way.
std::vector<Plan> moves_around(const Plan& plan) {
    std::vector<Plan> around;
    for (const Key way : {Key::LEFT, Key::RIGHT}) {
        for (const std::int32_t frames : WALKS_BEFORE) {
            Plan walked = plan;
            walked.steps.insert(walked.steps.begin() + 1, hold(way, frames));
            walked.words += std::format("; first walk {} {}", way == Key::LEFT ? "left" : "right", frames);
            around.push_back(std::move(walked));
        }

        for (const std::int32_t frames : RETREATS) {
            Plan retreat = plan;
            retreat.steps.push_back(wait(KEY_GAP * 3));
            retreat.steps.push_back(hold(way, frames));
            retreat.words += std::format("; retreat {} {}", way == Key::LEFT ? "left" : "right", frames);
            around.push_back(std::move(retreat));
        }
    }

    return around;
}

}  // namespace

Plan paced(const Plan& plan) {
    Plan slow{.steps = {}, .words = plan.words};
    bool roping = false;
    for (const Step& step : plan.steps) {
        roping = roping || step.what == Do::KEYS;
        const bool fires = (step.what == Do::TAP || step.what == Do::HOLD) && step.key == Key::SPACE;
        if (!roping && (fires || step.what == Do::CLICK)) {
            slow.steps.push_back({.what = Do::WAIT, .a = PACE_FIRE, .b = PACE_PAUSE});
        }

        slow.steps.push_back(step);
        if (!roping && step.what == Do::SELECT) {
            slow.steps.push_back({.what = Do::WAIT, .a = PACE_CHOSEN, .b = PACE_PAUSE});
        }
    }

    return slow;
}

namespace {

// The turn skipped.
Plan skip_plan() {
    return {.steps = {select(Weapon::SKIP_GO), wait(KEY_GAP * 2), tap(Key::SPACE), wait(KEY_GAP * 2)},
            .words = "skip the turn"};
}

// The items `turn`'s team can choose now that the planner attacks with,
// each with its coarse plans.
std::vector<std::vector<Candidate>> coarse_candidates(const sim::MatchState& state, Turn turn) {
    std::vector<std::vector<Candidate>> all;
    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        const Weapon weapon = sim::weapon_kind(kind);
        if (!attacks_with(weapon) || !can_choose(state, turn.team, weapon)) {
            continue;
        }

        const Use use = use_of(state, weapon);
        std::vector<Candidate> plans;
        for (Plan& plan : coarse_plans(weapon, use, state, turn)) {
            plans.push_back({.plan = std::move(plan), .weapon = weapon, .use = use});
        }

        if (!plans.empty()) {
            all.push_back(std::move(plans));
        }
    }

    return all;
}

// Which way the nearest enemy worm is from the worm of `turn`: -1 left, 1
// right; 1 with none.
std::int32_t way_to_fight(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr) {
        return 1;
    }

    const Place at = place_of(*worm);
    std::optional<Place> nearest_one;
    for (const Place enemy : enemies(state, turn.team)) {
        if (!nearest_one || distance(at, enemy) < distance(at, *nearest_one)) {
            nearest_one = enemy;
        }
    }

    return nearest_one && nearest_one->x < at.x ? -1 : 1;
}

// Which way `plan` goes: its first facing or arrow held; 0 for neither.
std::int32_t way_of(const Plan& plan) {
    for (const Step& step : plan.steps) {
        if (step.what == Do::FACE) {
            return step.a;
        }

        if (step.what == Do::HOLD && (step.key == Key::LEFT || step.key == Key::RIGHT)) {
            return step.key == Key::LEFT ? -1 : 1;
        }
    }

    return 0;
}

// The turns that only move the worm, each kind on its own so that each has
// its share of the search while the worm is out of reach of the fight, and
// all of them together, the crates' first, within it: going for a crate near by (crate_plans); walks
// and jumps (move_plans); a tunnel burned
// with the Blowtorch or drilled down; a girder between the worm and the
// nearest enemy worm; and the ways to travel: the Bungee, the Jet Pack and
// the Parachute, each turn ended as a walk's is, and the Teleport to a place
// within reach of an enemy worm.
std::vector<std::vector<Candidate>> move_candidates(const sim::MatchState& state, Turn turn) {
    std::vector<std::vector<Candidate>> kinds(2);
    for (Plan& plan : crate_plans(state, turn)) {
        const Weapon weapon = plan.steps.front().what == Do::SELECT ? Weapon::TELEPORT : Weapon::SKIP_GO;
        kinds.front().push_back({.plan = std::move(plan),
                                 .weapon = weapon,
                                 .use = weapon == Weapon::TELEPORT ? use_of(state, weapon) : Use::IN_PLACE,
                                 .moves = true});
    }

    for (Plan& plan : move_plans(state, turn)) {
        kinds[1].push_back({.plan = std::move(plan), .weapon = Weapon::SKIP_GO, .use = Use::IN_PLACE, .moves = true});
    }

    for (const Weapon tool : {Weapon::BLOW_TORCH, Weapon::PNEUMATIC_DRILL, Weapon::GIRDER, Weapon::BUNGEE,
                              Weapon::JET_PACK, Weapon::PARACHUTE, Weapon::TELEPORT}) {
        if (!can_choose(state, turn.team, tool)) {
            continue;
        }

        const Use use = use_of(state, tool);
        std::vector<Candidate>& moves = kinds.emplace_back();
        switch (tool) {
        case Weapon::PNEUMATIC_DRILL:
            moves.push_back({.plan = {.steps = {select(tool), wait(KEY_GAP * 2), tap(Key::SPACE), wait(KEY_GAP * 2)},
                                      .words = "drill down"},
                             .weapon = tool,
                             .use = Use::IN_PLACE,
                             .moves = true});
            break;
        case Weapon::BUNGEE:
        case Weapon::JET_PACK:
        case Weapon::PARACHUTE:
            for (Plan& plan : coarse_plans(tool, use, state, turn)) {
                plan.steps.push_back(wait(JUMP_LANDING));
                moves.push_back(
                    {.plan = skip_after(state, turn, std::move(plan)), .weapon = tool, .use = use, .moves = true});
            }

            break;
        case Weapon::TELEPORT:
            for (Plan& plan : teleport_travel_plans(state, turn)) {
                moves.push_back({.plan = std::move(plan), .weapon = tool, .use = use, .moves = true});
            }

            break;
        default:
            for (Plan& plan : coarse_plans(tool, use, state, turn)) {
                moves.push_back({.plan = std::move(plan), .weapon = tool, .use = use, .moves = true});
            }

            break;
        }
    }

    // A search that stops early has tried the moves toward the fight; those
    // for a crate go the crate's way.
    const std::int32_t toward = way_to_fight(state, turn);
    for (std::vector<Candidate>& moves : std::span(kinds).subspan(1)) {
        std::ranges::stable_partition(moves, [toward](const Candidate& move) { return way_of(move.plan) != -toward; });
    }

    std::erase_if(kinds, [](const std::vector<Candidate>& moves) { return moves.empty(); });
    // Within reach of the fight the moves share one item's part of the
    // search, the weapons having the rest; out of it, each way of moving
    // has its own.
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    const std::vector<Place> others = enemies(state, turn.team);
    if (worm != nullptr && !others.empty() && nearest(place_of(*worm), others) <= FAR_FROM_FIGHT && kinds.size() > 1) {
        std::vector<Candidate> all;
        for (std::vector<Candidate>& moves : kinds) {
            std::ranges::move(moves, std::back_inserter(all));
        }

        kinds.clear();
        kinds.push_back(std::move(all));
    }

    return kinds;
}

// The candidates taken in turn, one of each item's at a time, so that each
// item has its share of a budget that runs out.
std::vector<Candidate> interleaved(std::vector<std::vector<Candidate>>&& items) {
    std::vector<std::vector<Candidate>> taken = std::move(items);
    std::vector<Candidate> order;
    for (std::size_t round = 0;; ++round) {
        bool any = false;
        for (std::vector<Candidate>& plans : taken) {
            if (round < plans.size()) {
                order.push_back(std::move(plans[round]));
                any = true;
            }
        }

        if (!any) {
            return order;
        }
    }
}

class Search {
public:
    // With a clock, the search leaves `kept_ms` of the time it has for
    // what comes after it.
    Search(const Moment& from, Turn turn, const ThinkOptions& options, std::int64_t kept_ms = 0)
        : from_(from)
        , turn_(turn)
        , frames_left_(options.most_frames)
        , stop_(options.stop)
        , clock_(options.clock)
        , started_ms_(options.clock == nullptr ? 0 : options.clock->ms_left())
        , kept_ms_(kept_ms)
        , judging_(options.judging)
        , difficulty_(options.difficulty)
        , workers_(std::max<std::size_t>(options.workers, 1)) {}

    [[nodiscard]] bool spent() const { return frames_left() <= 0 || (stop_ != nullptr && stop_->load()); }

    // The frames the search may still rehearse: its own, and with a clock
    // no more than the time it has left holds at its pace so far.
    [[nodiscard]] std::int64_t frames_left() const { return std::min(frames_left_, frames_in_time(kept_ms_)); }

    // The frames the time left holds, short of `kept_ms`, at the search's
    // pace so far; without a clock, or before the pace is known, any.
    [[nodiscard]] std::int64_t frames_in_time(std::int64_t kept_ms) const {
        if (clock_ == nullptr) {
            return std::numeric_limits<std::int64_t>::max();
        }

        const std::int64_t left = clock_->ms_left();
        const std::int64_t taken = started_ms_ - left;
        if (taken < PACE_SAMPLE_MS || frames_ <= 0) {
            return left <= kept_ms ? 0 : std::numeric_limits<std::int64_t>::max();
        }

        return std::max<std::int64_t>(left - kept_ms, 0) * frames_ / taken;
    }

    // `candidate` rehearsed and judged, unless it was tried before.
    void judge(Candidate&& candidate) {
        std::vector<Candidate> one;
        one.push_back(std::move(candidate));
        judge_all(std::move(one));
    }

    // Each of `candidates` not tried before rehearsed and judged, in their
    // order, while the budget lasts and `enough`, if given, says not: a chunk
    // at a time, its plans rehearsed together on the workers and then
    // counted in turn until the budget is spent, so that the outcome is the
    // same whatever the number of workers.
    void judge_all(std::vector<Candidate>&& candidates, const std::function<bool()>& enough = {}) {
        const std::vector<Candidate> taken = std::move(candidates);
        std::set<std::string> seen;
        std::vector<Candidate> fresh;
        for (const Candidate& candidate : taken) {
            const std::string key = key_of(candidate.plan);
            if (!tried_.contains(key) && seen.insert(key).second) {
                fresh.push_back(candidate);
            }
        }

        const auto done = [this, &enough] { return spent() || (enough && enough()); };
        for (std::size_t next = 0; next < fresh.size() && !done();) {
            const std::size_t count = std::min(chunk(), fresh.size() - next);
            std::vector<Played> played = in_parallel<Played>(
                count, workers_, [this, &fresh, next](std::size_t index) { return play(fresh[next + index]); });
            for (std::size_t index = 0; index < count && !done(); ++index) {
                keep(std::move(fresh[next + index]), played[index]);
            }

            next += count;
        }
    }

    // How near each of `shots` comes to an enemy worm, flown and not played
    // out (choice.hh), a chunk at a time, counted in turn while `enough`
    // says not; one for each shot counted, in their order. Far for a plan the hands could not
    // finish.
    std::vector<std::int32_t> fly_all(const std::vector<Candidate>& shots, const std::function<bool()>& enough) {
        std::vector<std::int32_t> closest;
        for (std::size_t next = 0; next < shots.size() && !enough();) {
            const std::size_t count = std::min(chunk(), shots.size() - next);
            const std::vector<Flight> flights =
                in_parallel<Flight>(count, workers_, [this, &shots, next](std::size_t index) {
                    return wh::bot::fly(from_, shots[next + index].plan, turn_);
                });
            for (std::size_t index = 0; index < count && !enough(); ++index) {
                closest.push_back(flown(shots[next + index], flights[index]));
            }

            next += count;
        }

        return closest;
    }

    // The best kept attack not yet tuned, if any.
    Judged* untuned() {
        const auto found = std::ranges::find(attacks_, false, &Judged::tuned);
        return found == attacks_.end() ? nullptr : &*found;
    }

    [[nodiscard]] const std::vector<Judged>& kept() const { return kept_; }

    // The plans to choose from, the best first: those kept, the reasonable
    // attacks kept for tuning, the best turn that only moves the worm and
    // the best that moves it away. Where any is a reasonable attack, only
    // those: a turn that can hurt the enemy does, from any range. Where none
    // is, those that leave the worm where it stood cost STUCK_VALUE.
    [[nodiscard]] std::vector<Judged> finalists() const {
        std::vector<Judged> all;
        std::set<std::string> keys;
        const auto add = [&all, &keys](const Judged& one) {
            if (keys.insert(key_of(one.candidate.plan)).second) {
                all.push_back(one);
            }
        };

        std::ranges::for_each(kept_, add);
        for (const Judged& attack : attacks_) {
            if (attack.reasonable) {
                add(attack);
            }
        }

        if (best_move_) {
            add(*best_move_);
        }

        if (best_away_) {
            add(*best_away_);
        }

        if (std::ranges::any_of(all, &Judged::reasonable)) {
            std::erase_if(all, [](const Judged& one) { return !one.reasonable; });
        } else {
            for (Judged& one : all) {
                one.value -= one.moved < STUCK_PIXELS ? STUCK_VALUE : 0;
            }
        }

        std::ranges::stable_sort(all, std::greater{}, &Judged::value);
        return all;
    }

    [[nodiscard]] std::size_t tried() const { return tried_.size() + tried_elsewhere_; }

    // A shot flown and how near it came.
    struct Flown {
        Candidate candidate;
        std::int32_t closest = 0;
    };

    // The nearest few shots flown, the nearest first.
    [[nodiscard]] const std::vector<Flown>& nearest_flights() const { return flights_; }

    // Plans tried and frames spent outside the search, counted with its own.
    void spent_elsewhere(std::size_t tried, std::int64_t frames) {
        tried_elsewhere_ += tried;
        frames_ += frames;
    }

    // Frames to judge more plans with, on top of what is left of its own.
    void allow(std::int64_t frames) { frames_left_ = std::max<std::int64_t>(frames_left_, 0) + frames; }

    [[nodiscard]] std::int64_t frames() const { return frames_; }

private:
    // A plan rehearsed and judged, on a worker.
    struct Played {
        std::int64_t frames = 0;
        bool stopped = false;
        std::int64_t value = 0;
        std::vector<std::int32_t> after;
        std::uint32_t checksum = 0;
        bool reasonable = false;
        std::int32_t closest = 0;
        std::int32_t moved = 0;
    };

    [[nodiscard]] Played play(const Candidate& candidate) const {
        const Before before = before_of(from_.state, candidate.weapon);
        const Rehearsed done = rehearse(from_, candidate.plan, turn_);
        if (done.stopped) {
            Played stopped;
            stopped.frames = done.frames;
            stopped.stopped = true;
            return stopped;
        }

        return {.frames = done.frames,
                .value = judge_turn(candidate.weapon, before, done.rehearsal->state(), turn_, judging_, difficulty_),
                .after = done.after,
                .checksum = done.checksum,
                .reasonable = reasonable_attack(before.health, done.after, turn_),
                .closest = done.closest,
                .moved = moved(done.rehearsal->state())};
    }

    // How far the turn's worm ended from where it stood; 0 for one dead or
    // gone.
    [[nodiscard]] std::int32_t moved(const sim::MatchState& after) const {
        const sim::Worm* const start = worm_of(from_.state, turn_.team, turn_.worm);
        const sim::Worm* const end = worm_of(after, turn_.team, turn_.worm);
        if (start == nullptr || end == nullptr || health_of(after, turn_.team, turn_.worm) <= 0) {
            return 0;
        }

        return distance(place_of(*start), place_of(*end));
    }

    // The plans rehearsed together next: one for each worker, or fewer
    // where the frames left hold fewer at the plans' pace so far. Those
    // rehearsed past the budget are not counted.
    [[nodiscard]] std::size_t chunk() const {
        const std::size_t played = tried_.size() + tried_elsewhere_;
        if (played == 0 || frames_ <= 0) {
            return workers_;
        }

        const std::int64_t each = std::max<std::int64_t>(frames_ / static_cast<std::int64_t>(played), LEAST_FRAMES);
        const std::int64_t fits = std::max<std::int64_t>(frames_left() / each, 1);
        return std::min(workers_, static_cast<std::size_t>(fits));
    }

    // `candidate`'s play counted and, unless the hands could not finish it,
    // kept by its worth.
    void keep(Candidate&& candidate, const Played& played) {
        tried_.insert(key_of(candidate.plan));
        frames_left_ -= std::max<std::int64_t>(played.frames, LEAST_FRAMES);
        frames_ += played.frames;
        // A plan the hands could not finish is not played: what it does
        // depends on where they stopped.
        if (played.stopped) {
            return;
        }

        Judged judged{.candidate = std::move(candidate),
                      .value = played.value,
                      .after = played.after,
                      .checksum = played.checksum,
                      .tuned = false,
                      .reasonable = played.reasonable,
                      .closest = played.closest,
                      .moved = played.moved};
        if (judged.candidate.moves && (!best_move_ || judged.value > best_move_->value)) {
            best_move_ = judged;
        }

        // And the best that leaves where the worm stood (STUCK_PIXELS).
        if (judged.candidate.moves && judged.moved >= STUCK_PIXELS &&
            (!best_away_ || judged.value > best_away_->value)) {
            best_away_ = judged;
        }

        // The attacks are tuned apart from the turns that only move, which
        // would crowd out a far shot that missed: the nearest misses first.
        if (!judged.candidate.moves) {
            attacks_.push_back(judged);
            std::ranges::stable_sort(attacks_, std::greater{},
                                     [](const Judged& one) { return one.value + near_miss_value(one.closest); });
            if (attacks_.size() > KEPT) {
                attacks_.resize(KEPT);
            }
        }

        kept_.push_back(std::move(judged));
        std::ranges::stable_sort(kept_, [](const Judged& one, const Judged& other) { return one.value > other.value; });
        if (kept_.size() > KEPT) {
            kept_.resize(KEPT);
        }
    }

    // A shot's flight counted, and kept among the nearest for a rescue.
    std::int32_t flown(const Candidate& candidate, const Flight& flight) {
        frames_left_ -= std::max<std::int64_t>(flight.frames, LEAST_FRAMES);
        frames_ += flight.frames;
        ++tried_elsewhere_;
        const std::int32_t closest = flight.stopped ? nearest({}, {}) : flight.closest;
        if (!flight.stopped) {
            flights_.push_back({.candidate = candidate, .closest = closest});
            std::ranges::stable_sort(flights_, {}, &Flown::closest);
            if (flights_.size() > RESCUE_FLIGHTS) {
                flights_.resize(RESCUE_FLIGHTS);
            }
        }

        return closest;
    }

    const Moment& from_;
    Turn turn_;
    std::int64_t frames_left_ = 0;
    std::int64_t frames_ = 0;
    std::size_t tried_elsewhere_ = 0;
    const std::atomic<bool>* stop_ = nullptr;
    const ThinkClock* clock_ = nullptr;
    std::int64_t started_ms_ = 0;
    std::int64_t kept_ms_ = 0;
    Judging judging_ = Judging::POSITION;
    Difficulty difficulty_ = Difficulty::MEDIUM;
    std::size_t workers_ = 1;
    std::vector<Flown> flights_;
    std::set<std::string> tried_;
    std::vector<Judged> kept_;
    std::vector<Judged> attacks_;
    std::optional<Judged> best_move_;
    std::optional<Judged> best_away_;
};

// Whether `use` is aimed and charged: the shots the planner aims on flights.
[[nodiscard]] bool aimed(Use use) { return use == Use::CHARGED || use == Use::HOMING || use == Use::DOUBLED; }

// The aimed shots of `items` taken out and aimed: each flown, toward the
// fight first, within AIM_SHARE of the search's frames; the nearest few
// refined a step of aim, power or fuse at a time while a step brings them
// nearer; then played out in full, the refined first and the flights
// within NEAR_SHOT after, so that the search judges a far shot on target
// rather than the first coarse try at it.
void aim_shots(const sim::MatchState& state, Turn turn, std::vector<std::vector<Candidate>>& items, Search& search) {
    using Flown = Search::Flown;

    const std::int32_t toward = way_to_fight(state, turn);
    std::vector<std::vector<Candidate>> shots;
    for (std::vector<Candidate>& plans : items) {
        if (!plans.empty() && aimed(plans.front().use)) {
            std::ranges::stable_partition(plans,
                                          [toward](const Candidate& shot) { return way_of(shot.plan) != -toward; });
            shots.push_back(std::move(plans));
            plans.clear();
        }
    }

    std::erase_if(items, [](const std::vector<Candidate>& plans) { return plans.empty(); });
    // The stage's share of what the search has, what it took counted in:
    // with a clock, what the search has changes with its pace.
    const std::int64_t from_frames = search.frames();
    const auto spent = [&search, from_frames] {
        const std::int64_t taken = search.frames() - from_frames;
        return search.spent() || taken * AIM_SHARE >= taken + search.frames_left();
    };
    std::vector<Candidate> order = interleaved(std::move(shots));
    const std::vector<std::int32_t> flights = search.fly_all(order, spent);
    std::vector<Flown> flown;
    flown.reserve(flights.size());
    for (std::size_t index = 0; index < flights.size(); ++index) {
        flown.push_back({.candidate = std::move(order[index]), .closest = flights[index]});
    }

    std::ranges::stable_sort(flown, {}, &Flown::closest);
    std::vector<Flown> refined;
    for (std::size_t index = 0; index < flown.size() && index < AIM_REFINED; ++index) {
        Flown best = flown[index];
        for (std::int32_t round = 0; round < AIM_ROUNDS && best.closest > ON_TARGET && !spent(); ++round) {
            std::optional<Flown> nearer;
            std::vector<Candidate> steps;
            for (Plan& plan : neighbours(best.candidate.plan)) {
                steps.push_back({.plan = std::move(plan), .weapon = best.candidate.weapon, .use = best.candidate.use});
            }

            const std::vector<std::int32_t> stepped = search.fly_all(steps, spent);
            for (std::size_t step = 0; step < stepped.size(); ++step) {
                if (stepped[step] < (nearer ? nearer->closest : best.closest)) {
                    nearer = Flown{.candidate = std::move(steps[step]), .closest = stepped[step]};
                }
            }

            if (!nearer) {
                break;
            }

            best = std::move(*nearer);
        }

        refined.push_back(std::move(best));
    }

    std::vector<Candidate> played;
    played.reserve(refined.size() + AIM_PLAYED);
    for (Flown& shot : refined) {
        played.push_back(std::move(shot.candidate));
    }

    for (std::size_t index = 0; index < flown.size() && index < AIM_PLAYED && flown[index].closest <= NEAR_SHOT;
         ++index) {
        played.push_back(std::move(flown[index].candidate));
    }

    search.judge_all(std::move(played));
}

// The aim, in whole degrees above level, from `from` straight at `to`.
std::int32_t degrees_at(Place from, Place to) {
    constexpr double HALF_TURN = 180.0;
    const double rise = from.y - to.y;
    const double across = std::abs(to.x - from.x);
    return static_cast<std::int32_t>(std::lround(std::atan2(rise, across) * HALF_TURN / std::numbers::pi));
}

// The few shots a reply tries from `enemy`'s worm at `target`, facing it.
std::vector<Plan> reply_plans(const sim::MatchState& state, Turn enemy, Place from, Place target) {
    constexpr std::array SPREAD{-15, 0, 15, 30, 45};  // degrees about the straight line
    constexpr std::array POWERS{20, 32, 44};            // frames of the fire key
    constexpr std::array GUN_SPREAD{-8, 0, 8};
    constexpr std::int32_t LOWEST = -45;
    constexpr std::int32_t HIGHEST = 80;
    constexpr std::int32_t GRENADE_FUSE = 3;
    const std::int32_t way = target.x < from.x ? -1 : 1;
    const std::int32_t straight = degrees_at(from, target);
    std::vector<Plan> plans;
    for (const Weapon weapon : {Weapon::BAZOOKA, Weapon::GRENADE}) {
        if (!can_choose(state, enemy.team, weapon)) {
            continue;
        }

        for (const std::int32_t power : POWERS) {
            for (const std::int32_t spread : SPREAD) {
                const std::int32_t degrees = std::clamp(straight + spread, LOWEST, HIGHEST);
                Plan plan{.steps = {select(weapon), face(way), aim(AIM_LEVEL + (degrees * AIM_DEGREE))},
                          .words = std::format("{}, aim {:+}°, power {}", way_name(way), degrees, power)};
                if (weapon == Weapon::GRENADE) {
                    plan.steps.push_back(tap(DIGIT_KEYS[GRENADE_FUSE]));
                }

                plan.steps.push_back(hold(Key::SPACE, power));
                plans.push_back(std::move(plan));
            }
        }
    }

    if (can_choose(state, enemy.team, Weapon::SHOTGUN)) {
        for (const std::int32_t spread : GUN_SPREAD) {
            const std::int32_t degrees = std::clamp(straight + spread, LOWEST, HIGHEST);
            plans.push_back(
                {.steps = {select(Weapon::SHOTGUN), face(way), aim(AIM_LEVEL + (degrees * AIM_DEGREE)), tap(Key::SPACE),
                           wait_for(WormState::AIMING, 300), wait(KEY_GAP), tap(Key::SPACE)},
                 .words = std::format("shotgun {}, aim {:+}°", way_name(way), degrees)});
        }
    }

    return plans;
}

// A finalist weighed against the enemy's reply: its value with the enemy's
// sight of it taken out, the reply's measured cost put in instead.
std::int64_t replied(const Moment& from, Turn turn, const Judged& finalist, std::int64_t most_frames,
                     std::int64_t& frames) {
    const Rehearsed done = rehearse(from, finalist.candidate.plan, turn);
    frames += done.frames;
    const sim::MatchState& after = done.rehearsal->state();
    const std::int64_t value = finalist.value - exposure_value(after, turn);
    const Turn enemy = turn_of(after);
    if (done.ended || !done.rehearsal->playing() || enemy.team == 0 || enemy.team == turn.team) {
        return value;
    }

    return value -
           (reply_cost(done.rehearsal->moment(), turn.team, most_frames - done.frames, &frames) / REPLY_DIVISOR);
}

}  // namespace

std::int64_t reply_cost(const Moment& at, std::uint32_t team, std::int64_t most_frames, std::int64_t* frames) {
    const Turn enemy = turn_of(at.state);
    const sim::Worm* const shooter = worm_of(at.state, enemy.team, enemy.worm);
    if (enemy.team == 0 || enemy.team == team || shooter == nullptr) {
        return 0;
    }

    const Place from = place_of(*shooter);
    Place target = from;
    std::int32_t nearest_away = std::numeric_limits<std::int32_t>::max();
    for (const Place own : enemies(at.state, enemy.team)) {
        if (const std::int32_t away = distance(from, own); away < nearest_away) {
            nearest_away = away;
            target = own;
        }
    }

    if (nearest_away == std::numeric_limits<std::int32_t>::max()) {
        return 0;
    }

    const std::vector<std::int32_t> health = healths(at.state);
    const std::vector<std::int32_t> alive = alive_worms(at.state);
    const auto index = static_cast<std::size_t>(team - 1);
    std::int64_t worst = 0;
    std::int64_t left = most_frames;
    for (const Plan& plan : reply_plans(at.state, enemy, from, target)) {
        if (left <= 0) {
            break;
        }

        const Rehearsed done = rehearse(at, plan, enemy);
        left -= std::max<std::int64_t>(done.frames, LEAST_FRAMES);
        if (frames != nullptr) {
            *frames += done.frames;
        }

        if (done.stopped) {
            continue;
        }

        const std::int64_t lost = health.at(index) - healths(done.rehearsal->state()).at(index);
        const std::int64_t killed = alive.at(index) - alive_worms(done.rehearsal->state()).at(index);
        worst = std::max(worst, (OWN_POINT * lost) + (OWN_KILLED * killed));
    }

    return worst;
}

bool attacks_with(Weapon weapon) {
    switch (weapon) {
    case Weapon::NONE:
    case Weapon::MINE:
    case Weapon::BLOW_TORCH:
    case Weapon::PNEUMATIC_DRILL:
    case Weapon::GIRDER:
    case Weapon::BRIDGEKIT:
    case Weapon::NINJA_ROPE:
    case Weapon::BUNGEE:
    case Weapon::PARACHUTE:
    case Weapon::TELEPORT:
    case Weapon::SKIP_GO:
    case Weapon::SURRENDER:
    case Weapon::SELECT_WORM:
    case Weapon::FREEZE:
    case Weapon::JET_PACK:
    case Weapon::LOWGRAVITY:
    case Weapon::FASTWALK:
    case Weapon::LASERSIGHT:
    case Weapon::INVISIBILITY:
    case Weapon::DAMAGEX2:
    case Weapon::CRATESPY:
    case Weapon::DOUBLE_TIME:
    case Weapon::CRATE_SHOWER:
        return false;
    default:
        return true;
    }
}

namespace {

// The finalists of `search`, each weighed against the enemy's reply within
// the frames the search left; the best. The skipped turn is weighed with
// them only when none is worth more than a worm of the team's own.
Thought weighed(const Moment& from, Turn turn, const Search& search, std::vector<Judged> finalists,
                const ThinkOptions& options) {
    std::size_t tried = search.tried();
    std::int64_t frames = search.frames();
    if (finalists.front().value < -OWN_KILLED && can_choose(from.state, turn.team, Weapon::SKIP_GO)) {
        // Judged however late: a skip chosen beats a turn stood idle.
        Search skip(from, turn, {.most_frames = MOST_REHEARSAL_FRAMES, .judging = options.judging});
        skip.judge({.plan = skip_plan(), .weapon = Weapon::SKIP_GO, .use = Use::IN_PLACE});
        tried += 1;
        frames += skip.frames();
        if (!skip.kept().empty()) {
            finalists.push_back(skip.kept().front());
        }
    }

    const std::int64_t each = (options.most_frames / REPLY_SHARE) / static_cast<std::int64_t>(finalists.size());
    // The search kept at least one plan: the first is always weighed, the
    // rest while the thought is not stopped.
    std::size_t best = 0;
    std::int64_t best_value = replied(from, turn, finalists.front(), each, frames);
    for (std::size_t index = 1; index < finalists.size(); ++index) {
        if (options.stop != nullptr && options.stop->load()) {
            break;
        }

        if (const std::int64_t value = replied(from, turn, finalists[index], each, frames); value > best_value) {
            best_value = value;
            best = index;
        }
    }

    const Judged& chosen = finalists[best];
    return {.plan = chosen.candidate.plan,
            .weapon = chosen.candidate.weapon,
            .value = best_value,
            .after = chosen.after,
            .checksum = chosen.checksum,
            .plans_tried = tried,
            .frames = frames};
}

// Where the luck is guessed, each finalist played with more lucks and its
// value made their mean, so that a plan good only with the luck guessed
// first is not chosen for it; the best first again. A plan whose second
// luck leaves the teams as its first did is left at that: chance has no
// say in it.
void guessed(const Moment& from, Turn turn, std::vector<Judged>& finalists, Search& search,
             const ThinkOptions& options) {
    if (from.luck == 0) {
        return;
    }

    for (Judged& finalist : finalists) {
        if ((options.stop != nullptr && options.stop->load()) || search.frames_in_time(0) <= 0) {
            break;
        }

        const Before before = before_of(from.state, finalist.candidate.weapon);
        std::int64_t total = finalist.value;
        std::int64_t count = 1;
        for (std::uint32_t draw = 1; draw < LUCK_GUESSES; ++draw) {
            Moment other = from;
            other.luck = luck_after(from.luck, GUESS_DRAWS + draw);
            const Rehearsed done = rehearse(other, finalist.candidate.plan, turn);
            search.spent_elsewhere(1, done.frames);
            if (done.stopped) {
                continue;
            }

            total += judge_turn(finalist.candidate.weapon, before, done.rehearsal->state(), turn, options.judging,
                                options.difficulty);
            ++count;
            if (draw == 1 && done.after == finalist.after) {
                break;
            }
        }

        finalist.value = total / count;
    }

    std::ranges::stable_sort(finalists, std::greater{}, &Judged::value);
}

// A thought out of time with nothing to play: the nearest shots flown and
// the rough plans judged within RESCUE_FRAMES however late, the nearest
// first, then the turns that move; the finalists of those.
std::vector<Judged> rescued(const Moment& from, Turn turn, const ThinkOptions& options, Search& search) {
    Search rescue(from, turn,
                  {.most_frames = RESCUE_FRAMES, .judging = options.judging, .difficulty = options.difficulty});
    for (const Search::Flown& flown : search.nearest_flights()) {
        Candidate shot = flown.candidate;
        rescue.judge(std::move(shot));
    }

    std::vector<std::vector<Candidate>> items = coarse_candidates(from.state, turn);
    if (options.judging == Judging::POSITION) {
        std::ranges::move(move_candidates(from.state, turn), std::back_inserter(items));
    }

    rescue.judge_all(interleaved(std::move(items)));

    search.spent_elsewhere(rescue.tried(), rescue.frames());
    return rescue.finalists();
}

// On Easy, one of the better rough plans: of those kept worth at least an
// EASY_SHARE of the best's worth, the one a mix of the match's step and the
// team picks, so the same turn always plays the same. The best when it is
// worth nothing.
const Judged* rough_pick(const std::vector<Judged>& kept, const sim::MatchState& state, Turn turn) {
    if (kept.empty()) {
        return nullptr;
    }

    const std::int64_t best = kept.front().value;
    if (best <= 0) {
        return &kept.front();
    }

    const auto good = static_cast<std::size_t>(
        std::ranges::count_if(kept, [best](const Judged& one) { return one.value * EASY_SHARE >= best; }));
    // The best is always one of them.
    if (good <= 1) {
        return &kept.front();
    }

    const std::size_t pick = ((state.data.frame.frame * EASY_MIX) + turn.team) % good;
    return &kept.at(pick);
}

// On Easy the hands slip: the plan picked plays with one of the small
// changes tuning tries (a few degrees of aim, a little more or less power, a
// walk a little off), which one by the same mix as the pick. The slip is
// rehearsed and judged, so the turn plays as its rehearsal says. None for a
// plan with nothing to slip, or one the hands cannot finish.
std::optional<Thought> slipped(const Moment& from, Turn turn, const Judged& picked, const ThinkOptions& options,
                               std::size_t tried, std::int64_t frames) {
    std::vector<Plan> slips = neighbours(picked.candidate.plan);
    if (slips.empty()) {
        return std::nullopt;
    }

    const std::size_t which = ((from.state.data.frame.frame * EASY_MIX) + turn.team + 1) % slips.size();
    const Weapon weapon = picked.candidate.weapon;
    const Before before = before_of(from.state, weapon);
    const Rehearsed done = rehearse(from, slips[which], turn);
    if (done.stopped) {
        return std::nullopt;
    }

    const std::int64_t value =
        judge_turn(weapon, before, done.rehearsal->state(), turn, options.judging, options.difficulty);
    return Thought{.plan = std::move(slips[which]),
                   .weapon = weapon,
                   .value = value,
                   .after = done.after,
                   .checksum = done.checksum,
                   .plans_tried = tried + 1,
                   .frames = frames + done.frames};
}

}  // namespace

namespace {

// The turn think() chooses, its keys as quick as the hands go.
Thought quick_thought(const Moment& from, Turn turn, const ThinkOptions& options) {
    const bool easy = options.difficulty == Difficulty::EASY;
    const bool replies = options.weigh_replies && options.judging == Judging::POSITION && !easy;
    ThinkOptions searching = options;
    searching.most_frames = replies ? options.most_frames - (options.most_frames / REPLY_SHARE) : options.most_frames;
    searching.most_frames = easy ? options.most_frames / EASY_FRAMES : searching.most_frames;
    // With a clock, the search leaves the rope's share of the time and the
    // end's.
    const bool ropes_too = options.rope && options.judging == Judging::POSITION && !easy;
    const std::int64_t had_ms = options.clock == nullptr ? 0 : options.clock->ms_left();
    const std::int64_t end_ms = had_ms / END_SHARE;
    Search search(from, turn, searching, end_ms + (ropes_too ? had_ms / ROPE_SHARE : 0));
    // A worm that sees no enemy worm (setup_value) tries its moves first,
    // with up to MOVES_FIRST_SHARE of the frames: stuck in a pit, its way
    // out is the turn, and the aiming would take half the time before the
    // moves are reached. Those left wait with the others.
    const bool position = options.judging == Judging::POSITION;
    if (position && setup_value(from.state, turn) == 0) {
        const std::int64_t until = search.frames_left() - (search.frames_left() / MOVES_FIRST_SHARE);
        search.judge_all(interleaved(move_candidates(from.state, turn)),
                         [&search, until] { return search.frames_left() <= until; });
    }

    std::vector<std::vector<Candidate>> items = coarse_candidates(from.state, turn);
    // Easy's worms fire their first rough tries; the others aim.
    if (!easy) {
        aim_shots(from.state, turn, items, search);
    }

    if (position) {
        std::ranges::move(move_candidates(from.state, turn), std::back_inserter(items));
    }

    search.judge_all(interleaved(std::move(items)));

    // The best few attacks tuned, a step at a time, until the budget runs
    // out or no step betters them; each tuned plan tried with a walk first
    // and a retreat after once. The turns that only move come in lengths
    // enough already, and are not tuned.
    std::set<std::string> moved;
    while (!easy && !search.spent()) {
        Judged* const next = search.untuned();
        if (next == nullptr) {
            break;
        }

        next->tuned = true;
        const Candidate base = next->candidate;
        std::vector<Plan> tries = neighbours(base.plan);
        if (moved.insert(key_of(base.plan)).second && base.plan.steps.size() > 1) {
            std::ranges::move(moves_around(base.plan), std::back_inserter(tries));
        }

        std::vector<Candidate> tuned;
        tuned.reserve(tries.size());
        for (Plan& plan : tries) {
            tuned.push_back({.plan = std::move(plan), .weapon = base.weapon, .use = base.use});
        }

        search.judge_all(std::move(tuned));
    }

    // The rope's turns last, with frames of their own: a thought stopped
    // before its end loses them rather than the weapons' plans. The best
    // of them are weighed with the plans the search kept.
    const std::int64_t rope_frames = std::min(options.most_frames / ROPE_SHARE, search.frames_in_time(end_ms));
    if (ropes_too && rope_frames > 0) {
        RopeTurns ropes = rope_turns(from, turn,
                                     {.most_frames = rope_frames,
                                      .stop = options.stop,
                                      .judging = options.judging,
                                      .difficulty = options.difficulty});
        search.spent_elsewhere(ropes.tried, ropes.frames);
        search.allow(static_cast<std::int64_t>(ropes.plans.size()) * MOST_REHEARSAL_FRAMES);
        std::vector<Candidate> roped;
        roped.reserve(ropes.plans.size());
        for (Plan& plan : ropes.plans) {
            roped.push_back({.plan = std::move(plan), .weapon = Weapon::NINJA_ROPE, .use = Use::ROPE, .moves = true});
        }

        search.judge_all(std::move(roped));
    }

    std::vector<Judged> finalists = search.finalists();
    if (finalists.empty()) {
        finalists = rescued(from, turn, options, search);
    }

    guessed(from, turn, finalists, search, options);
    if (replies && !finalists.empty()) {
        return weighed(from, turn, search, std::move(finalists), options);
    }

    // Nothing to do, or nothing that does not cost the team more than a worm
    // of its own: the turn is skipped.
    const Judged* const best = easy                ? rough_pick(finalists, from.state, turn)
                               : finalists.empty() ? nullptr
                                                   : &finalists.front();
    if ((best == nullptr || best->value < -OWN_KILLED) && can_choose(from.state, turn.team, Weapon::SKIP_GO)) {
        // Judged however late: a skip chosen beats a turn stood idle.
        Search skip(from, turn, {.most_frames = MOST_REHEARSAL_FRAMES, .judging = options.judging});
        skip.judge({.plan = skip_plan(), .weapon = Weapon::SKIP_GO, .use = Use::IN_PLACE});
        if (!skip.kept().empty() && (best == nullptr || skip.kept().front().value > best->value)) {
            const Judged& skipped = skip.kept().front();
            return {.plan = skipped.candidate.plan,
                    .weapon = Weapon::SKIP_GO,
                    .value = skipped.value,
                    .after = skipped.after,
                    .checksum = skipped.checksum,
                    .plans_tried = search.tried() + 1,
                    .frames = search.frames() + skip.frames()};
        }
    }

    if (best == nullptr) {
        Thought none;
        none.plans_tried = search.tried();
        none.frames = search.frames();
        return none;
    }

    if (easy && best->value > 0) {
        if (std::optional<Thought> slip = slipped(from, turn, *best, options, search.tried(), search.frames())) {
            return std::move(*slip);
        }
    }

    return {.plan = best->candidate.plan,
            .weapon = best->candidate.weapon,
            .value = best->value,
            .after = best->after,
            .checksum = best->checksum,
            .plans_tried = search.tried(),
            .frames = search.frames()};
}

}  // namespace

Thought think(const Moment& from, Turn turn, const ThinkOptions& options) {
    Thought thought = quick_thought(from, turn, options);
    if (!options.paced || thought.plan.steps.empty()) {
        return thought;
    }

    // At a player's pace the turn is rehearsed once more; should the pauses
    // change how it ends (a mine went off, a worm slid), it is played as
    // quick as the hands go.
    Plan slow = paced(thought.plan);
    const Rehearsed done = rehearse(from, slow, turn);
    ++thought.plans_tried;
    thought.frames += done.frames;
    if (done.stopped || done.after != thought.after) {
        return thought;
    }

    thought.plan = std::move(slow);
    thought.checksum = done.checksum;
    return thought;
}

}  // namespace wh::bot
