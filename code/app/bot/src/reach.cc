// SPDX-License-Identifier: GPL-3.0-or-later
// Where the turn's worm can get to: walks, jumps and the ways to travel
// played on from place to place in copies of the match.
#include <wh/bot/reach.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/rope_search.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/bot/vehicle_plans.hh>
#include <wh/bot/way_field.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <array>
#include <format>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <tuple>
#include <utility>

#include "in_parallel.hh"

namespace wh::bot {

namespace {

// A walk that gains fewer pixels than this between two looks is against a
// wall.
constexpr std::int32_t BLOCKED_PIXELS = 2;
// The frames the arrow keys are up after a walk, before anything else.
constexpr std::int32_t LET_UP = 2;
// The frames after a jump's key before the worm is looked at: it winds up
// first, and stands still until then.
constexpr std::int32_t LEAP_STARTS = 12;
// The swings on the rope tried after each catch, in moves of
// ROPE_MOVE_FRAMES, and the moves between two looks at where letting go
// would land the worm.
constexpr std::int32_t ROPE_SWINGS = 10;
constexpr std::int32_t ROPE_LOOK = 2;
// Far, for the distance to no enemy worm.
constexpr std::int32_t FAR = std::numeric_limits<std::int32_t>::max();
// With a crate to take first, the places moved on from together for being
// nearest it, and as many with it taken for being nearest an enemy worm; the
// rest of the round is spread as ever.
constexpr std::size_t SEEKING = 4;
// A vehicle farther than this is not made for.
constexpr std::int32_t FARTHEST_VEHICLE = 600;

// What one move from a place found: the places, and the frames it took.
struct Found {
    std::vector<Spot> spots;
    std::int64_t frames = 0;
};

// A move to play from a place: a walk looked at on its way, the rope thrown
// and swung on, or some steps played to their end.
struct Move {
    enum class Kind : std::uint8_t {
        WALK,
        STEPS,
        SWING
    };

    std::size_t from = 0;  // the place, by its index
    Kind kind = Kind::STEPS;
    std::int32_t way = 0;
    std::int32_t wind = 0;  // the arrow held with a swing's
    Weapon tool = Weapon::NONE;
    Plan plan;
};

[[nodiscard]] bool at_rest(WormState state) { return state == WormState::IDLE || state == WormState::AIMING; }

class ReachSearch {
public:
    ReachSearch(Turn turn, const ReachOptions& options) : turn_(turn), options_(options) {}

    Reach run(const Moment& from) {
        // Where the worm stands, once it is at rest: after a shot it may
        // still be in its recoil.
        Spot start;
        start.copy = std::make_shared<const Rehearsal>(from);
        const sim::Worm* const worm = worm_of(from.state, turn_.team, turn_.worm);
        if (worm == nullptr || playing_team(from.state) != turn_.team) {
            return {};
        }

        health_ = health_of(from.state, turn_.team, turn_.worm);
        if (from.record != nullptr && owes_crate(options_.rules, *from.record)) {
            if (const std::vector<Place> sought = crates_asked_for(from.state, options_.rules.crate); !sought.empty()) {
                to_crate_.emplace(from.state, sought);
            }
        }

        if (options_.vehicles) {
            free_vehicles_ = free_vehicles(from.state);
            const Place at = place_of(*worm);
            std::erase_if(free_vehicles_, [at](Place vehicle) { return distance(at, vehicle) > FARTHEST_VEHICLE; });
            std::ranges::stable_sort(free_vehicles_, {}, [at](Place vehicle) { return distance(at, vehicle); });
        }

        Rehearsal copy(from);
        Found stood = rested(copy, start, {}, {}, 0);
        count(stood);
        if (stood.spots.empty()) {
            return std::move(reach_);
        }

        take(std::move(stood.spots.front()));
        if (options_.travels) {
            play(travels());
        }

        for (std::size_t next = 0; next < reach_.spots.size() && !enough();) {
            const std::vector<std::size_t> round = round_from(next);
            next = reach_.spots.size();
            std::vector<Move> moves;
            for (const std::size_t index : round) {
                std::ranges::move(moves_from(index), std::back_inserter(moves));
            }

            play(moves);
        }

        return std::move(reach_);
    }

private:
    [[nodiscard]] bool enough() const { return options_.enough && options_.enough(reach_.frames); }

    void count(const Found& found) {
        ++reach_.tried;
        reach_.frames += found.frames;
    }

    // `spot` among the places, unless one like it is there.
    void take(Spot&& spot) {
        const TurnRecord* const record = spot.copy->record();
        if (record != nullptr && breach(options_.rules, *record, spot.copy->state()).has_value()) {
            return;
        }

        if (squares_.insert({spot.at.x / SPOT_SQUARE, spot.at.y / SPOT_SQUARE, spot.beside, seeks(spot)}).second) {
            reach_.spots.push_back(std::move(spot));
        }
    }

    // Whether the worm still has to take a crate at `spot`, and there is one.
    [[nodiscard]] bool seeks(const Spot& spot) const {
        return to_crate_.has_value() && owes_crate(options_.rules, *spot.copy->record());
    }

    // `moves` played, a batch at a time, and what they find
    // taken in their order.
    void play(const std::vector<Move>& moves) {
        const std::size_t chunk = batch_for(options_.workers);
        for (std::size_t next = 0; next < moves.size() && !enough(); next += chunk) {
            const std::size_t some = std::min(chunk, moves.size() - next);
            std::vector<Found> found =
                in_parallel<Found>(some, options_.workers,
                                   [this, &moves, next](std::size_t index) { return played(moves[next + index]); });
            for (Found& one : found) {
                if (enough()) {
                    break;
                }

                count(one);
                for (Spot& spot : one.spots) {
                    take(std::move(spot));
                }
            }
        }
    }

    // The places to move on from next, of those from `first` on: beside an
    // enemy worm there is nowhere better to go; of the rest, those spread
    // widest, the nearest to an enemy worm first.
    [[nodiscard]] std::vector<std::size_t> round_from(std::size_t first) const {
        std::vector<std::size_t> open;
        for (std::size_t index = first; index < reach_.spots.size(); ++index) {
            if (!reach_.spots[index].beside && reach_.spots[index].frames < options_.longest) {
                open.push_back(index);
            }
        }

        const auto away = [this](std::size_t index) {
            const Spot& spot = reach_.spots[index];
            return nearest(spot.at, enemies(spot.copy->state(), turn_.team));
        };
        std::vector<std::size_t> round;
        // The nearest few by `far` of those that seek the crate, or have it.
        const auto lead = [this, &open, &round](bool seeking, const auto& far) {
            for (std::size_t taken = 0; taken < SEEKING; ++taken) {
                const auto best = std::ranges::min_element(open, {}, [&](std::size_t index) {
                    return seeks(reach_.spots[index]) == seeking ? far(index) : FAR;
                });
                if (best == open.end() || seeks(reach_.spots[*best]) != seeking) {
                    break;
                }

                round.push_back(*best);
                open.erase(best);
            }
        };
        if (to_crate_) {
            lead(true, [this](std::size_t index) { return to_crate_->from(reach_.spots[index].at); });
            lead(false, away);
        }

        // The nearest few to each vehicle and gun nobody sits in, for the worm
        // to climb into.
        for (const Place vehicle : free_vehicles_) {
            const auto best = std::ranges::min_element(
                open, {}, [&](std::size_t index) { return distance(reach_.spots[index].at, vehicle); });
            if (best != open.end() && round.size() < REACH_ROUND / 2) {
                round.push_back(*best);
                open.erase(best);
            }
        }

        while (round.size() < REACH_ROUND && !open.empty()) {
            const auto apart = [this, &round](std::size_t index) {
                std::int32_t least = FAR;
                for (const std::size_t taken : round) {
                    least = std::min(least, distance(reach_.spots[index].at, reach_.spots[taken].at));
                }

                return least;
            };
            const auto best =
                round.empty() ? std::ranges::min_element(open, {}, away) : std::ranges::max_element(open, {}, apart);
            round.push_back(*best);
            open.erase(best);
        }

        std::ranges::sort(round);
        return round;
    }

    // The walks and jumps from a place. A place a walk was looked at is not
    // walked on from: the walk goes on itself.
    [[nodiscard]] std::vector<Move> moves_from(std::size_t index) const {
        const Spot& spot = reach_.spots[index];
        const bool walked = !spot.steps.empty() && walked_to(spot);
        std::vector<Move> moves;
        for (const std::int32_t way : {-1, 1}) {
            if (!walked) {
                moves.push_back({.from = index, .kind = Move::Kind::WALK, .way = way, .plan = {}});
            }

            for (const Key jump : {Key::RETURN, Key::BACKSPACE}) {
                moves.push_back({.from = index,
                                 .kind = Move::Kind::STEPS,
                                 .way = way,
                                 .plan = {.steps = {face(way), tap(jump), wait(LEAP_STARTS)},
                                          .words = std::format("{} {}", jump == Key::RETURN ? "jump" : "backflip",
                                                               way_name(way))}});
            }
        }

        return moves;
    }

    // Whether the last move to `spot` was a walk: its steps end with the
    // arrows let up, and perhaps the wait for the worm to stand.
    [[nodiscard]] static bool walked_to(const Spot& spot) {
        const auto held = std::ranges::find_if(spot.steps.rbegin(), spot.steps.rend(),
                                               [](const Step& step) { return step.what != Do::WAIT; });
        return held != spot.steps.rend() && held->what == Do::KEYS && held->b == 0 && held->a == LET_UP;
    }

    // The ways to travel from where the worm stands: a swing on the rope
    // from each aim, and the plans of the other tools.
    [[nodiscard]] std::vector<Move> travels() const {
        const sim::MatchState& state = reach_.spots.front().copy->state();
        std::vector<Move> moves;
        if (can_choose(state, turn_.team, Weapon::NINJA_ROPE)) {
            for (const std::int32_t wind : {0, ARROW_UP}) {
                for (const RopeAim at : rope_aims()) {
                    moves.push_back({.from = 0,
                                     .kind = Move::Kind::SWING,
                                     .way = at.way,
                                     .wind = wind,
                                     .tool = Weapon::NINJA_ROPE,
                                     .plan = {.steps = rope_throw(at),
                                              .words = std::format("rope {} {:+}°", way_name(at.way), at.degrees)}});
                }
            }
        }

        for (const Weapon tool : {Weapon::JET_PACK, Weapon::PARACHUTE, Weapon::BUNGEE}) {
            if (!can_choose(state, turn_.team, tool)) {
                continue;
            }

            for (Plan& plan : coarse_plans(tool, use_of(state, tool), state, turn_)) {
                moves.push_back(
                    {.from = 0, .kind = Move::Kind::STEPS, .way = 0, .wind = 0, .tool = tool, .plan = std::move(plan)});
            }
        }

        return moves;
    }

    // `move` played from its place, on a worker.
    [[nodiscard]] Found played(const Move& move) const {
        const Spot& from = reach_.spots[move.from];
        Rehearsal copy(from.copy->moment());
        switch (move.kind) {
        case Move::Kind::WALK:
            return walk(copy, from, move.way);
        case Move::Kind::SWING:
            return swing(copy, from, move);
        case Move::Kind::STEPS:
            break;
        }

        const Played done = act(copy, move.plan.steps, 0);
        Found found{.spots = {}, .frames = done.frames};
        if (done.finished) {
            Found stood = rested(copy, from, move.plan.steps, move.plan.words, done.frames);
            found.frames += stood.frames;
            for (Spot& spot : stood.spots) {
                spot.cost += spent(from, spot, move.tool);
                found.spots.push_back(std::move(spot));
            }
        }

        return found;
    }

    // A walk one way, looked at as it goes, until a wall, a fall or its
    // longest.
    [[nodiscard]] Found walk(Rehearsal& copy, const Spot& from, std::int32_t way) const {
        const std::int32_t arrow = way < 0 ? ARROW_LEFT : ARROW_RIGHT;
        const std::vector<Place> others = enemies(copy.state(), turn_.team);
        Found found;
        Place last = from.at;
        bool was_beside = from.beside;
        Hands hands(
            {.steps = std::vector<Step>(static_cast<std::size_t>(WALK_LOOKS), keys(arrow, WALK_LOOK)), .words = {}},
            turn_);
        const auto look = [&](std::int32_t frames) {
            Rehearsal stop(copy.moment());
            const std::vector<Step> steps{keys(arrow, frames), keys(0, LET_UP)};
            const Played let_up = act(stop, {steps.back()}, 0);
            Found stood =
                rested(stop, from, steps, std::format("walk {} {}", way_name(way), frames), frames + let_up.frames);
            found.frames += let_up.frames + stood.frames;
            std::ranges::move(stood.spots, std::back_inserter(found.spots));
        };
        for (std::int32_t frame = 1; frame <= WALK_LOOK * WALK_LOOKS && from.frames + frame < options_.longest;
             ++frame) {
            copy.frame(hands);
            ++found.frames;
            const sim::Worm* const worm = worm_of(copy.state(), turn_.team, turn_.worm);
            if (worm == nullptr || !going(copy.state())) {
                break;
            }

            const Place at = place_of(*worm);
            const bool now_beside = beside(at, others);
            const bool due = frame % WALK_LOOK == 0;
            if (due || (now_beside && !was_beside)) {
                look(frame);
            }

            was_beside = now_beside;
            const WormState state = state_of(copy.state(), turn_.team, turn_.worm);
            // Off a ledge: the last look, or this one, says where it lands.
            if (due && (state != WormState::WALKING || std::abs(at.x - last.x) < BLOCKED_PIXELS)) {
                break;
            }

            last = due ? at : last;
        }

        return found;
    }

    // The rope thrown and swung on one way, let go of now and then in a
    // copy to see where the worm lands.
    [[nodiscard]] Found swing(Rehearsal& copy, const Spot& from, const Move& move) const {
        const Played thrown = act(copy, move.plan.steps, 0);
        Found found{.spots = {}, .frames = thrown.frames};
        if (!thrown.finished) {
            return found;
        }

        std::vector<Step> steps = move.plan.steps;
        std::int32_t frames = thrown.frames;
        const Step swung = keys((move.way < 0 ? ARROW_LEFT : ARROW_RIGHT) | move.wind, ROPE_MOVE_FRAMES);
        for (std::int32_t swings = 1; swings <= ROPE_SWINGS; ++swings) {
            const Played on = act(copy, {swung}, 0);
            found.frames += on.frames;
            frames += on.frames;
            steps.push_back(swung);
            if (!on.finished || state_of(copy.state(), turn_.team, turn_.worm) != WormState::NINJA_ROPE ||
                from.frames + frames >= options_.longest) {
                break;
            }

            if (swings % ROPE_LOOK != 0) {
                continue;
            }

            Rehearsal let_go(copy.moment());
            std::vector<Step> all = steps;
            all.push_back(tap(Key::SPACE));
            const Played gone = act(let_go, {all.back()}, 0);
            Found stood = rested(let_go, from, all,
                                 std::format("{}, swing{} {}, let go", move.plan.words,
                                             move.wind != 0 ? " winding in" : "", swings * ROPE_MOVE_FRAMES),
                                 frames + gone.frames);
            found.frames += gone.frames + stood.frames;
            for (Spot& spot : stood.spots) {
                spot.cost += spent(from, spot, move.tool);
                found.spots.push_back(std::move(spot));
            }
        }

        return found;
    }

    struct Played {
        std::int32_t frames = 0;
        bool finished = false;  // the hands did every step, in the worm's own turn
    };

    // `steps` played on in `copy` until the hands rest.
    [[nodiscard]] Played act(Rehearsal& copy, const std::vector<Step>& steps, std::int32_t frames) const {
        Hands hands({.steps = steps, .words = {}}, turn_);
        Played done{.frames = frames, .finished = false};
        while (!hands.idle() && done.frames < options_.longest) {
            copy.frame(hands);
            ++done.frames;
            if (!going(copy.state())) {
                return done;
            }
        }

        done.finished = hands.idle() && !hands.stopped();
        return done;
    }

    // The worm's turn goes on, and nothing has hurt it.
    [[nodiscard]] bool going(const sim::MatchState& state) const {
        return playing_team(state) == turn_.team && !round_over(state) &&
               health_of(state, turn_.team, turn_.worm) >= health_;
    }

    // Where the worm comes to rest in `copy`, `steps` and `words` having
    // taken it there from `from` in `frames`: none if it does not.
    [[nodiscard]] Found rested(Rehearsal& copy, const Spot& from, std::span<const Step> steps, std::string_view words,
                               std::int32_t frames) const {
        Found found;
        Hands rest({}, turn_);
        std::int32_t waited = 0;
        while (!at_rest(state_of(copy.state(), turn_.team, turn_.worm))) {
            if (waited >= REST_MOST || !going(copy.state())) {
                return found;
            }

            copy.frame(rest);
            ++waited;
            ++found.frames;
        }

        const sim::Worm* const worm = worm_of(copy.state(), turn_.team, turn_.worm);
        if (worm == nullptr || !going(copy.state()) || from.frames + frames + waited > options_.longest) {
            return found;
        }

        Spot spot{.at = place_of(*worm),
                  .steps = from.steps,
                  .words = from.words,
                  .frames = from.frames + frames + waited,
                  .cost = from.cost,
                  .beside = false,
                  .copy = std::make_shared<const Rehearsal>(copy.moment())};
        spot.beside = beside(spot.at, enemies(copy.state(), turn_.team));
        spot.steps.insert(spot.steps.end(), steps.begin(), steps.end());
        // A wait of n frames lets the next step act on the frame after n + 1.
        if (waited > 0) {
            spot.steps.push_back(wait(waited - 1));
        }

        if (!words.empty()) {
            spot.words += std::format("{}{}", spot.words.empty() ? "" : ", ", words);
        }

        found.spots.push_back(std::move(spot));
        return found;
    }

    // What `tool`'s use between `from` and `to` is worth, where the team has
    // a count of it.
    [[nodiscard]] static std::int64_t spent(const Spot& from, const Spot& to, Weapon tool) {
        return tool != Weapon::NONE && ammo_of(to.copy->state(), tool) < ammo_of(from.copy->state(), tool) ? SPENT_VALUE
                                                                                                           : 0;
    }

    [[nodiscard]] static bool beside(Place at, std::span<const Place> others) {
        return std::ranges::any_of(others, [at](Place other) {
            return std::abs(at.x - other.x) <= BESIDE_ACROSS && std::abs(at.y - other.y) <= BESIDE_UP;
        });
    }

    Turn turn_;
    ReachOptions options_;
    std::int32_t health_ = 0;
    std::set<std::tuple<std::int32_t, std::int32_t, bool, bool>> squares_;
    std::optional<WayField> to_crate_;  // the ways to the crates sought, while any is
    std::vector<Place> free_vehicles_;  // within reach at a guess, the nearest first
    Reach reach_;
};

}  // namespace

Reach reach(const Moment& from, Turn turn, const ReachOptions& options) { return ReachSearch(turn, options).run(from); }

}  // namespace wh::bot
