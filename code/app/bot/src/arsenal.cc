// SPDX-License-Identifier: GPL-3.0-or-later
// The bot's turn in a real match: every item tried coarsely, the best few
// tuned, within a budget of rehearsed frames.
#include <wh/bot/arsenal.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <format>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace wh::bot {

namespace {

// The plans kept for tuning, the best first.
constexpr std::size_t KEPT = 4;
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

struct Candidate {
    Plan plan;
    Weapon weapon = Weapon::NONE;
    Use use = Use::IN_PLACE;
};

struct Judged {
    Candidate candidate;
    std::int64_t value = 0;
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    bool tuned = false;  // its neighbours have been tried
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
            if (step.a > KEY_GAP * 4) {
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

// The items `turn`'s team can choose now that the planner attacks with,
// each with its coarse plans.
std::vector<std::vector<Candidate>> coarse_candidates(const sim::MatchState& state, Turn turn) {
    std::vector<std::vector<Candidate>> all;
    for (std::size_t kind = 1; kind < ids::WEAPON_COUNT; ++kind) {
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

// The turns that only move the worm: walks and jumps (move_plans); a tunnel
// burned with the Blowtorch or drilled down; a girder between the worm and
// the nearest enemy worm.
std::vector<Candidate> move_candidates(const sim::MatchState& state, Turn turn) {
    std::vector<Candidate> moves;
    for (Plan& plan : move_plans(state, turn)) {
        moves.push_back({.plan = std::move(plan), .weapon = Weapon::SKIP_GO, .use = Use::IN_PLACE});
    }

    for (const Weapon tool : {Weapon::BLOW_TORCH, Weapon::PNEUMATIC_DRILL, Weapon::GIRDER}) {
        if (!can_choose(state, turn.team, tool)) {
            continue;
        }

        if (tool == Weapon::PNEUMATIC_DRILL) {
            moves.push_back({.plan = {.steps = {select(tool), wait(KEY_GAP * 2), tap(Key::SPACE), wait(KEY_GAP * 2)},
                                      .words = "drill down"},
                             .weapon = tool,
                             .use = Use::IN_PLACE});
            continue;
        }

        const Use use = use_of(state, tool);
        for (Plan& plan : coarse_plans(tool, use, state, turn)) {
            moves.push_back({.plan = std::move(plan), .weapon = tool, .use = use});
        }
    }

    return moves;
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
    Search(const Moment& from, Turn turn, const ThinkOptions& options)
        : from_(from)
        , turn_(turn)
        , frames_left_(options.most_frames)
        , stop_(options.stop)
        , judging_(options.judging) {}

    [[nodiscard]] bool spent() const { return frames_left_ <= 0 || (stop_ != nullptr && stop_->load()); }

    // `candidate` rehearsed and judged, unless it was tried before.
    void judge(Candidate&& candidate) {
        if (spent() || !tried_.insert(key_of(candidate.plan)).second) {
            return;
        }

        const Before before = before_of(from_.state, candidate.weapon);
        const Rehearsed done = rehearse(from_, candidate.plan, turn_);
        frames_left_ -= std::max<std::int64_t>(done.frames, LEAST_FRAMES);
        frames_ += done.frames;
        // A plan the hands could not finish is not played: what it does
        // depends on where they stopped.
        if (done.stopped) {
            return;
        }

        const std::int64_t value = judge_turn(candidate.weapon, before, done.rehearsal->state(), turn_, judging_);
        kept_.push_back({.candidate = std::move(candidate),
                         .value = value,
                         .after = done.after,
                         .checksum = done.checksum,
                         .tuned = false});
        std::ranges::stable_sort(kept_, [](const Judged& one, const Judged& other) { return one.value > other.value; });
        if (kept_.size() > KEPT) {
            kept_.resize(KEPT);
        }
    }

    // The best kept plan not yet tuned, if any.
    Judged* untuned() {
        const auto found = std::ranges::find(kept_, false, &Judged::tuned);
        return found == kept_.end() ? nullptr : &*found;
    }

    [[nodiscard]] const std::vector<Judged>& kept() const { return kept_; }

    [[nodiscard]] std::size_t tried() const { return tried_.size(); }

    [[nodiscard]] std::int64_t frames() const { return frames_; }

private:
    const Moment& from_;
    Turn turn_;
    std::int64_t frames_left_ = 0;
    std::int64_t frames_ = 0;
    const std::atomic<bool>* stop_ = nullptr;
    Judging judging_ = Judging::POSITION;
    std::set<std::string> tried_;
    std::vector<Judged> kept_;
};

}  // namespace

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

Thought think(const Moment& from, Turn turn, const ThinkOptions& options) {
    Search search(from, turn, options);
    std::vector<std::vector<Candidate>> items = coarse_candidates(from.state, turn);
    if (options.judging == Judging::POSITION) {
        if (std::vector<Candidate> moves = move_candidates(from.state, turn); !moves.empty()) {
            items.push_back(std::move(moves));
        }
    }

    for (Candidate& candidate : interleaved(std::move(items))) {
        search.judge(std::move(candidate));
    }

    // The best few tuned, a step at a time, until the budget runs out or
    // no step betters them; each tuned plan tried with a walk first and a
    // retreat after once.
    std::set<std::string> moved;
    while (!search.spent()) {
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

        for (Plan& plan : tries) {
            search.judge({.plan = std::move(plan), .weapon = base.weapon, .use = base.use});
        }
    }

    // Nothing worth doing: the turn is skipped, which is worth nothing.
    const Judged* const best = search.kept().empty() ? nullptr : &search.kept().front();
    if ((best == nullptr || best->value < 0) && can_choose(from.state, turn.team, Weapon::SKIP_GO)) {
        Search skip(from, turn,
                    {.most_frames = MOST_REHEARSAL_FRAMES, .stop = options.stop, .judging = options.judging});
        skip.judge({.plan = {.steps = {select(Weapon::SKIP_GO), wait(KEY_GAP * 2), tap(Key::SPACE), wait(KEY_GAP * 2)},
                             .words = "skip the turn"},
                    .weapon = Weapon::SKIP_GO,
                    .use = Use::IN_PLACE});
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

    return {.plan = best->candidate.plan,
            .weapon = best->candidate.weapon,
            .value = best->value,
            .after = best->after,
            .checksum = best->checksum,
            .plans_tried = search.tried(),
            .frames = search.frames()};
}

}  // namespace wh::bot
