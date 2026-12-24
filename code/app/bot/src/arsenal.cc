// SPDX-License-Identifier: GPL-3.0-or-later
// The bot's turn in a real match: every item tried coarsely, the best few
// tuned, within a budget of rehearsed frames.
#include <wh/bot/arsenal.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/crafting.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/misses.hh>
#include <wh/bot/position.hh>
#include <wh/bot/reach.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rope_search.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/bot/vehicle_plans.hh>
#include <wh/bot/way_field.hh>
#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/state/vehicle_kind.hh>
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
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "in_parallel.hh"

namespace wh::bot {

namespace {

// The plans kept to choose from, and the attacks kept for tuning, the best
// first.
constexpr std::size_t KEPT = 4;
// On Easy, the share of the thought's frames it is thought through in.
constexpr std::int64_t EASY_FRAMES = 4;
// How far a tuning step moves each kind of value.
constexpr std::array AIM_TUNING{-6, -3, 3, 6};    // degrees
constexpr std::array POWER_TUNING{-4, -2, 2, 4};  // frames of the fire key
constexpr std::array WALK_TUNING{-25, -10, 10, 25};
constexpr std::array WAIT_TUNING{-15, 15};
constexpr std::array POINT_TUNING{-20, -8, 8, 20};  // pixels
constexpr std::array FUSE_TUNING{-1, 1};
constexpr std::array DRIVE_TUNING{-12, 12};  // pixels
constexpr std::array WATCH_TUNING{-150, 150};  // what setting a walker off is worth at least
constexpr std::int32_t SHORTEST_FUSE = 1;
constexpr std::int32_t LONGEST_FUSE = 5;
// A plan's frames are at least one, so the budget always runs down.
constexpr std::int64_t LEAST_FRAMES = 1;
// Aiming: the nearest flights refined, and the rounds of refining each at
// most; a shot this near an enemy worm is on target; and the flights
// played out in full, the nearest first, those this near at most.
constexpr std::size_t AIM_REFINED = 4;
constexpr std::int32_t AIM_ROUNDS = 8;
constexpr std::int32_t ON_TARGET = 10;
constexpr std::size_t AIM_PLAYED = 8;
constexpr std::int32_t NEAR_SHOT = 120;
// Under rules as many times the flights are refined and played: the nearest
// may be shots they refuse, straight ones or bombs that come to rest.
constexpr std::size_t RULED_FLIGHTS = 4;
// Where the luck is guessed (Moment::luck), each finalist is played with
// this many lucks at most, and judged by their mean.
constexpr std::uint32_t LUCK_GUESSES = 3;
// The plays each finalist is judged over where the hands miss.
constexpr std::uint32_t MISS_GUESSES = 5;
// The misses drawn for the turn to play with, until one keeps its rules.
constexpr std::int32_t LAWFUL_MISSES = 4;
// The draws of luck_after() the guesses take, past those the rehearsal
// itself takes.
constexpr std::uint32_t GUESS_DRAWS = 100;
// With a clock (ThinkOptions::clock): the time a thought keeps for its end,
// a share of what it had; the time it rehearses for before it trusts its
// pace; and the flights it keeps for a rescue.
constexpr std::int64_t END_SHARE = 8;
constexpr std::int64_t PACE_SAMPLE_MS = 100;
constexpr std::size_t RESCUE_FLIGHTS = 6;
// The search's stages, each by how far through its frames the search is as
// it ends, in hundredths: the places the worm can get to (with a way to
// travel, REACH_TRAVELS_UNTIL), the shots aimed from where it stands, the
// rough plans of every other item and the turns that only move, the shots
// and blows from the places picked, the tuning, and the retreats.
constexpr std::int64_t HUNDREDTHS = 100;
// The share of the frames rough plans take at a time once the stages are
// over, between tunings.
constexpr std::int64_t LEFTOVER_STEP = 5;
constexpr std::int64_t LEFTOVER_UNTIL = 94;
// How near an enemy worm's direction a gun's rough aim is to be judged
// among the first, in degrees.
constexpr std::int32_t ROUGH_GUN_DEGREES = 15;
constexpr std::int64_t REACH_UNTIL = 8;
constexpr std::int64_t REACH_TRAVELS_UNTIL = 18;
constexpr std::int64_t AIM_UNTIL = 38;
constexpr std::int64_t ROUGH_UNTIL = 55;
// With a vehicle or a mounted gun in reach, after the shots from where the worm
// stands: the shells of a Tank or a Mortar aimed, what else can be done with
// them, and then the rough plans.
constexpr std::int64_t SHELLS_UNTIL = 44;
constexpr std::int64_t VEHICLES_UNTIL = 53;
constexpr std::int64_t ROUGH_VEHICLES_UNTIL = 61;
constexpr std::int64_t PLACES_AIM_UNTIL = 70;
constexpr std::int64_t PLACES_UNTIL = 78;
constexpr std::int64_t TUNE_UNTIL = 90;
// The places a turn attacks from, besides where the worm stands, and how
// far apart they are at least.
constexpr std::size_t MOST_PLACES = 10;
constexpr std::int32_t PLACE_SPACING = 36;
// The time a turn keeps for its attack once the worm is in place, and the
// longest a worm is on its way, in frames.
constexpr std::int32_t ATTACK_FRAMES = 350;
constexpr std::int32_t LONGEST_WAY = 900;
// From a place, the shots aimed go toward the enemy, and a gun is fired
// within GUN_STEP degrees of the straight line at a worm in clear sight.
constexpr std::int32_t GUN_STEP = 4;
constexpr std::int32_t GUN_RANGE = 600;
// The attacks given a retreat, the places each retreat is played to, and
// how far apart those are.
constexpr std::size_t RETREATED = 3;
constexpr std::size_t RETREAT_PLACES = 4;
constexpr std::int32_t RETREAT_SPACING = 30;
// The longest a retreat is looked for; the match's own time ends it sooner.
constexpr std::int32_t LONGEST_RETREAT = 500;
// A turn with no reasonable attack from where the worm stands: a plan that
// gains nothing costs IDLE_VALUE, and STUCK_VALUE where it leaves the worm
// within STUCK_PIXELS of there too, as a player stuck in a pit climbs, ropes
// or teleports out rather than wait there turn after turn, or walk to and fro.
// A gain is a crate taken; a way to the enemy shorter by OPENED_VALUE of what
// it costs (approach_value); a shot the worm had not; cover better by
// COVERED_VALUE (shelter_value), a girder's too, but not laid twice; or a shot
// that comes within DUG_PIXELS of an enemy worm: it digs that worm's cover
// away, where a skipped turn does nothing.
constexpr std::int32_t STUCK_PIXELS = 100;
constexpr std::int64_t IDLE_VALUE = 150;
constexpr std::int64_t STUCK_VALUE = 300;
constexpr std::int64_t OPENED_VALUE = 25;
constexpr std::int64_t COVERED_VALUE = 50;
constexpr std::int32_t DUG_PIXELS = 60;
// The turns of a lull after which each way of moving has a share of the search
// of its own within reach of the fight too, and the Teleport tries places with
// a shot as well as the nearest: a turn or two that hurt nobody are no sign
// that the weapons need less, and a place with a shot is in the enemy's sight.
constexpr std::int32_t IMPATIENT_TURNS = 3;

// Where the rules ask for a crate first (search_crate_first), the stages
// again: the places the worm can get to, until CRATE_REACH_UNTIL; the rope's
// share of what is left then, one in this many; and from there on, each by the
// hundredths it takes: the turns that only move, with a way to a crate found
// or none; the blows from the places with a crate taken, and the shots, with
// a rope to attack from or none. The rope's turns from those places take
// CRATE_SWINGS_SHARE hundredths of what is left after them.
constexpr std::int64_t CRATE_REACH_UNTIL = 25;
constexpr std::int64_t CRATE_ROPE_SHARE = 3;
constexpr std::int64_t CRATE_FOUND_MOVES = 5;
constexpr std::int64_t CRATE_MOVES = 15;
constexpr std::int64_t CRATE_BLOWS = 10;
constexpr std::int64_t CRATE_SHOTS_ROPING = 3;
constexpr std::int64_t CRATE_SHOTS = 25;
constexpr std::int64_t CRATE_SWINGS_SHARE = 70;
// The rope's searches run beside each other at least, and the places with a
// crate taken they start from at most.
constexpr std::size_t ROPE_SEARCHES = 6;
constexpr std::size_t ROPE_PLACES = 4;
// The time a turn keeps for its attack once the crate is taken: an attack
// from the rope is quicker than one aimed.
constexpr std::int32_t CRATE_ATTACK_FRAMES = 200;

struct Candidate {
    Plan plan;  // from `at` where it is given, else from where the worm stands
    Weapon weapon = Weapon::NONE;
    Use use = Use::IN_PLACE;
    bool moves = false;  // a turn that only moves the worm
    // The place the worm goes to first, and the match with it there.
    std::shared_ptr<const Spot> at = nullptr;
    // What the counted items its way there used up are worth.
    std::int64_t cost = 0;
};

struct Judged {
    Candidate candidate;
    std::int64_t value = 0;
    std::int64_t promise = 0;  // what it is tuned for: its value and how near it came
    std::vector<std::int32_t> after;
    std::uint32_t checksum = 0;
    bool tuned = false;       // its neighbours have been tried
    bool reasonable = false;  // a reasonable attack (judge.hh)
    std::int32_t closest = 0; // how near its shots came to an enemy worm
    std::int32_t moved = 0;   // how far the worm ended from where it stood
    bool gained = false;      // the turn gained something without hurting anyone
    // What the turn is worth beside its end while no attack is reasonable:
    // near misses for it, a turn that gains nothing against it (IDLE_VALUE).
    std::int64_t beside = 0;

    [[nodiscard]] std::int64_t worth() const { return value + beside; }
};

// A plan's steps as text, so a plan tried once is not tried again.
std::string key_of(const Plan& plan) {
    std::string key;
    for (const Step& step : plan.steps) {
        key += std::format("{}:{}:{}:{}:{}:{}:{}:{};", std::to_underlying(step.what), std::to_underlying(step.key),
                           step.a, step.b, std::to_underlying(step.weapon), std::to_underlying(step.other), step.frames,
                           step.within);
    }

    return key;
}

// Whether the enemy teams of `turn` lost any health.
[[nodiscard]] bool hurt_enemy(const Before& before, std::span<const std::int32_t> after, Turn turn) {
    for (std::size_t index = 0; index < before.health.size() && index < after.size(); ++index) {
        if (before.sides[index] != before.sides.at(turn.team - 1) && after[index] < before.health[index]) {
            return true;
        }
    }

    return false;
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

// `candidate`'s whole turn: the way to its place, if it has one, and its plan.
Plan whole(const Candidate& candidate) {
    if (candidate.at == nullptr) {
        return candidate.plan;
    }

    Plan plan{.steps = candidate.at->steps, .words = candidate.at->words};
    plan.steps.insert(plan.steps.end(), candidate.plan.steps.begin(), candidate.plan.steps.end());
    if (!candidate.plan.words.empty()) {
        plan.words += std::format("; {}", candidate.plan.words);
    }

    return plan;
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
        case Do::DRIVE:
            for (const std::int32_t pixels : DRIVE_TUNING) {
                moved.a = step.a + pixels;
                near.push_back(changed(plan, index, moved, std::format("stop {:+}", pixels)));
            }

            break;
        case Do::WATCH:
            for (const std::int32_t worth : WATCH_TUNING) {
                moved.a = std::max(step.a + worth, 1);
                near.push_back(changed(plan, index, moved, std::format("set off worth {:+}", worth)));
            }

            break;
        case Do::SELECT:
        case Do::FACE:
        case Do::HOLD_TWO:
        case Do::KEYS:
        case Do::POINT_CRATE:
        case Do::CLICK:
        case Do::WAIT_STATE:
        case Do::WAIT_SHOT:
            break;
        }
    }

    return near;
}

}  // namespace

Plan paced(const Plan& plan) {
    Plan slow{.steps = {}, .words = plan.words};
    bool roping = false;
    Weapon chosen = Weapon::NONE;
    for (const Step& step : plan.steps) {
        // A rope chain's moves are KEYS steps, and so is a walk, which keeps
        // no time: the chain begins with the rope and ends with the next item.
        if (step.what == Do::SELECT) {
            roping = false;
            chosen = step.weapon;
        }

        roping = roping || (step.what == Do::KEYS && chosen == Weapon::NINJA_ROPE);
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

// The draw this turn's coarse plans are varied by, after a turn that got
// nowhere: the match's frame, so that each turn has its own and a turn thought
// again the same. 0 for the plans as they are.
std::uint32_t variation(const sim::MatchState& state, Turn turn, const Taste& taste) {
    return taste.lull.turns > 0 ? luck_after(state.data.frame.frame, turn.team) : 0;
}

// The coarse plans for `weapon` (item_plans.hh), varied() by `draw`.
std::vector<Plan> rough_plans(Weapon weapon, Use use, const sim::MatchState& state, Turn turn, std::uint32_t draw) {
    std::vector<Plan> plans = coarse_plans(weapon, use, state, turn);
    if (draw != 0) {
        std::ranges::transform(plans, plans.begin(), [draw](const Plan& plan) { return varied(plan, draw); });
    }

    return plans;
}

// The items `turn`'s team can choose now that the planner attacks with,
// each with its coarse plans.
std::vector<std::vector<Candidate>> coarse_candidates(const sim::MatchState& state, Turn turn, const Taste& taste) {
    const std::uint32_t draw = variation(state, turn, taste);
    std::vector<std::vector<Candidate>> all;
    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        const Weapon weapon = sim::weapon_kind(kind);
        if (!attacks_with(weapon) || !can_choose(state, turn.team, weapon)) {
            continue;
        }

        const Use use = use_of(state, weapon);
        std::vector<Candidate> plans;
        for (Plan& plan : rough_plans(weapon, use, state, turn, draw)) {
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
// its share of the search while the worm is out of reach of the fight or the
// team's turns get nowhere, and all of them together, the crates' first,
// else: going for a crate near by (crate_plans); walks
// and jumps (move_plans); a tunnel burned
// with the Blowtorch or drilled down; a girder between the worm and the
// nearest enemy worm; and the ways to travel: the Bungee, the Jet Pack and
// the Parachute, each turn ended as a walk's is, and the Teleport to a place
// within reach of an enemy worm.
std::vector<std::vector<Candidate>> move_candidates(const sim::MatchState& state, Turn turn, const Taste& taste) {
    const std::uint32_t draw = variation(state, turn, taste);
    std::vector<std::vector<Candidate>> kinds(2);
    for (Plan& plan : crate_plans(state, turn)) {
        const Weapon weapon = plan.steps.front().what == Do::SELECT ? Weapon::TELEPORT : Weapon::SKIP_GO;
        kinds.front().push_back({.plan = std::move(plan),
                                 .weapon = weapon,
                                 .use = weapon == Weapon::TELEPORT ? use_of(state, weapon) : Use::IN_PLACE,
                                 .moves = true});
    }

    for (Plan& plan : move_plans(state, turn)) {
        kinds[1].push_back({.plan = draw == 0 ? std::move(plan) : varied(std::move(plan), draw),
                            .weapon = Weapon::SKIP_GO,
                            .use = Use::IN_PLACE,
                            .moves = true});
    }

    for (const Weapon tool : {Weapon::BLOW_TORCH, Weapon::PNEUMATIC_DRILL, Weapon::GIRDER, Weapon::BUNGEE,
                              Weapon::JET_PACK, Weapon::PARACHUTE, Weapon::TELEPORT}) {
        const Weapon used = tool_held(state, turn.team, tool);
        if (!can_choose(state, turn.team, used)) {
            continue;
        }

        const Use use = use_of(state, used);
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
            for (Plan& plan : rough_plans(tool, use, state, turn, draw)) {
                plan.steps.push_back(wait(JUMP_LANDING));
                moves.push_back(
                    {.plan = skip_after(state, turn, std::move(plan)), .weapon = tool, .use = use, .moves = true});
            }

            break;
        case Weapon::TELEPORT:
            for (Plan& plan : teleport_travel_plans(state, turn, taste.lull.turns >= IMPATIENT_TURNS, used)) {
                moves.push_back({.plan = std::move(plan), .weapon = used, .use = use, .moves = true});
            }

            break;
        default:
            for (Plan& plan : rough_plans(used, use, state, turn, draw)) {
                moves.push_back({.plan = std::move(plan), .weapon = used, .use = use, .moves = true});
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
    // has its own, and so it has once the team's turns get nowhere.
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    const std::vector<Place> others = enemies(state, turn.team);
    if (taste.lull.turns < IMPATIENT_TURNS && worm != nullptr && !others.empty() &&
        nearest(place_of(*worm), others) <= FAR_FROM_FIGHT && kinds.size() > 1) {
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

// Whether `use` is aimed and charged: the shots the planner aims on flights.
[[nodiscard]] bool aimed(Use use) { return use == Use::CHARGED || use == Use::HOMING || use == Use::DOUBLED; }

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
        , taste_(options.taste)
        , rules_(options.rules)
        , workers_(std::max<std::size_t>(options.workers, 1))
        , approach_(approach_value(from.state, turn))
        , shelter_(shelter_value(from.state, turn))
        , crates_(crates_taken(from.state))
        , has_shot_(setup_value(from.state, turn) > 0) {}

    [[nodiscard]] bool spent() const { return frames_left() <= 0 || (stop_ != nullptr && stop_->load()); }

    // Whether the turn keeps to rules besides the match's.
    [[nodiscard]] bool ruled() const { return rules_.any(); }

    // The frames the search may still rehearse: its own, and with a clock
    // no more than the time it has left holds at its pace so far.
    [[nodiscard]] std::int64_t frames_left() const { return std::min(frames_left_, frames_in_time(kept_ms_)); }

    // The frames the time left holds, short of `kept_ms`, at the search's
    // pace so far, `more` frames rehearsed that it has not counted yet with
    // its own; without a clock, or before the pace is known, any.
    [[nodiscard]] std::int64_t frames_in_time(std::int64_t kept_ms, std::int64_t more = 0) const {
        if (clock_ == nullptr) {
            return std::numeric_limits<std::int64_t>::max();
        }

        const std::int64_t left = clock_->ms_left();
        const std::int64_t taken = started_ms_ - left;
        const std::int64_t done = frames_ + more;
        if (taken < PACE_SAMPLE_MS || done <= 0) {
            return left <= kept_ms ? 0 : std::numeric_limits<std::int64_t>::max();
        }

        return std::max<std::int64_t>(left - kept_ms, 0) * done / taken;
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
            const std::string key = key_of(whole(candidate));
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
                    const Candidate& shot = shots[next + index];
                    return wh::bot::fly(start_of(shot), shot.plan, turn_);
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

    // The attacks kept for tuning, the best first.
    [[nodiscard]] const std::vector<Judged>& attacks() const { return attacks_; }

    // The match `candidate`'s plan starts from.
    [[nodiscard]] Moment start_of(const Candidate& candidate) const {
        return candidate.at != nullptr ? candidate.at->copy->moment() : from_;
    }

    // How far through its frames the search is, in hundredths, `more` frames
    // rehearsed that it has not counted yet with its own.
    [[nodiscard]] std::int64_t progress(std::int64_t more = 0) const {
        const std::int64_t done = frames_ + more;
        const std::int64_t left =
            std::max<std::int64_t>(std::min(frames_left_ - more, frames_in_time(kept_ms_, more)), 0);
        return done + left <= 0 ? HUNDREDTHS : done * HUNDREDTHS / (done + left);
    }

    // Plans tried and frames spent by a stage of the search with tries of
    // its own, taken off the search's frames.
    void took(std::size_t tried, std::int64_t frames) {
        spent_elsewhere(tried, frames);
        frames_left_ -= frames;
    }

    // The plans to choose from, the best first: those kept, the reasonable
    // attacks kept for tuning, the best turn that only moves the worm and
    // the best that moves it away. Where any is a reasonable attack, only
    // those: a turn that can hurt the enemy does, from any range. Where none
    // is, those that gain nothing cost IDLE_VALUE or STUCK_VALUE.
    [[nodiscard]] std::vector<Judged> finalists() const {
        std::vector<Judged> all = candidates();
        if (std::ranges::any_of(all, &Judged::reasonable)) {
            std::erase_if(all, [](const Judged& one) { return !one.reasonable; });
            std::ranges::for_each(all, [](Judged& one) { one.beside = 0; });
        } else {
            std::ranges::for_each(all, [](Judged& one) { one.value += one.beside; });
        }

        std::ranges::stable_sort(all, std::greater{}, &Judged::value);
        return all;
    }

    // The plans finalists() leaves out for a reasonable attack, the best
    // first: what the turn is for if every such attack would cost the team
    // more than it gains once its misses are counted.
    [[nodiscard]] std::vector<Judged> besides_attacks() const {
        std::vector<Judged> others = candidates();
        std::erase_if(others, [](const Judged& one) { return one.reasonable; });
        std::ranges::for_each(others, [](Judged& one) { one.value += one.beside; });
        std::ranges::stable_sort(others, std::greater{}, &Judged::value);
        return others;
    }

    // What finalists() chooses from, each plan once.
    [[nodiscard]] std::vector<Judged> candidates() const {
        std::vector<Judged> all;
        std::set<std::string> keys;
        const auto add = [&all, &keys](const Judged& one) {
            Plan plan = whole(one.candidate);
            if (keys.insert(key_of(plan)).second) {
                Judged& added = all.emplace_back(one);
                added.candidate.plan = std::move(plan);
                added.candidate.at = nullptr;
            }
        };

        std::ranges::for_each(kept_, add);
        for (const Judged& attack : attacks_) {
            if (attack.reasonable || digs(attack)) {
                add(attack);
            }
        }

        if (best_move_) {
            add(*best_move_);
        }

        if (best_away_) {
            add(*best_away_);
        }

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
    // Whether `one` is an attack whose shot is seen in flight, and so said
    // to land where it does.
    [[nodiscard]] static bool digs(const Judged& one) {
        const Use use = one.candidate.use;
        return !one.candidate.moves && (aimed(use) || use == Use::TARGETED || use == Use::FLIER);
    }

    // A plan rehearsed and judged, on a worker.
    struct Played {
        std::int64_t frames = 0;
        bool stopped = false;
        std::int64_t value = 0;
        std::int64_t promise = 0;
        std::vector<std::int32_t> after;
        std::uint32_t checksum = 0;
        bool reasonable = false;
        std::int32_t closest = 0;
        std::int32_t moved = 0;
        bool gained = false;
        bool lawful = true;  // it keeps to the thought's rules
    };

    [[nodiscard]] Played play(const Candidate& candidate) const {
        const Before before = before_of(from_.state, candidate.weapon);
        const Rehearsed done = rehearse(start_of(candidate), candidate.plan, turn_);
        if (done.stopped) {
            Played stopped;
            stopped.frames = done.frames;
            stopped.stopped = true;
            return stopped;
        }

        const sim::MatchState& state = done.rehearsal->state();
        const std::int64_t value = judge_turn(candidate.weapon, before, state, turn_, taste_) - candidate.cost;
        // The land an attack opens is no sign that it may hurt someone once
        // tuned.
        const std::int64_t opening = hurt_enemy(before, done.after, turn_) ? 0 : way_value(state, turn_, taste_.lull);
        return {.frames = done.frames,
                .value = value,
                .promise = value - opening + near_miss_value(done.closest),
                .after = done.after,
                .checksum = done.checksum,
                .reasonable = reasonable_attack(before.health, done.after, before.sides, turn_),
                .closest = done.closest,
                .moved = moved(state),
                .gained = gained(state),
                .lawful = lawful(rules_, done)};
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

    // Whether the turn gained something for the worm (IDLE_VALUE).
    [[nodiscard]] bool gained(const sim::MatchState& after) const {
        return health_of(after, turn_.team, turn_.worm) > 0 &&
               (crates_taken(after) > crates_ || (!has_shot_ && setup_value(after, turn_) > 0) ||
                approach_value(after, turn_) >= approach_ + OPENED_VALUE ||
                shelter_value(after, turn_) >= shelter_ + COVERED_VALUE);
    }

    // The plans rehearsed together next: a few for each worker (batch_for), or
    // fewer where the frames left hold fewer at the plans' pace so far. Those
    // rehearsed past the budget are not counted.
    [[nodiscard]] std::size_t chunk() const {
        const std::size_t played = tried_.size() + tried_elsewhere_;
        if (played == 0 || frames_ <= 0) {
            return batch_for(workers_);
        }

        const std::int64_t each = std::max<std::int64_t>(frames_ / static_cast<std::int64_t>(played), LEAST_FRAMES);
        const std::int64_t fits = std::max<std::int64_t>(frames_left() / each, 1);
        return std::min(batch_for(workers_), static_cast<std::size_t>(fits));
    }

    // `candidate`'s play counted and, unless the hands could not finish it,
    // kept by its worth.
    void keep(Candidate&& candidate, const Played& played) {
        tried_.insert(key_of(whole(candidate)));
        frames_left_ -= std::max<std::int64_t>(played.frames, LEAST_FRAMES);
        frames_ += played.frames;
        // A plan the hands could not finish is not played: what it does
        // depends on where they stopped. Nor is one that breaks a rule.
        if (played.stopped || !played.lawful) {
            return;
        }

        Judged judged{.candidate = std::move(candidate),
                      .value = played.value,
                      .promise = played.promise,
                      .after = played.after,
                      .checksum = played.checksum,
                      .tuned = false,
                      .reasonable = played.reasonable,
                      .closest = played.closest,
                      .moved = played.moved,
                      .gained = played.gained};
        const bool dug = digs(judged) && judged.closest <= DUG_PIXELS;
        const std::int64_t idle = judged.moved < STUCK_PIXELS ? STUCK_VALUE : IDLE_VALUE;
        judged.beside = (digs(judged) ? near_miss_value(judged.closest) : 0) - (judged.gained || dug ? 0 : idle);
        if (judged.candidate.moves && (!best_move_ || judged.worth() > best_move_->worth())) {
            best_move_ = judged;
        }

        // And the best that leaves where the worm stood (STUCK_PIXELS).
        if (judged.candidate.moves && judged.moved >= STUCK_PIXELS &&
            (!best_away_ || judged.worth() > best_away_->worth())) {
            best_away_ = judged;
        }

        // The attacks are tuned apart from the turns that only move, which
        // would crowd out a far shot that missed: the nearest misses first.
        if (!judged.candidate.moves) {
            attacks_.push_back(judged);
            std::ranges::stable_sort(attacks_, std::greater{}, &Judged::promise);
            if (attacks_.size() > KEPT) {
                attacks_.resize(KEPT);
            }
        }

        kept_.push_back(std::move(judged));
        // A reasonable attack before any other turn, whatever a lull makes
        // those worth: finalists() chooses among them alone.
        std::ranges::stable_sort(kept_, std::greater{},
                                 [](const Judged& one) { return std::pair(one.reasonable, one.worth()); });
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
    Taste taste_;
    RuleSet rules_;
    std::size_t workers_ = 1;
    // The way to the enemy, the cover and the crates taken as the turn
    // starts, and whether the worm has a shot.
    std::int64_t approach_ = 0;
    std::int64_t shelter_ = 0;
    std::int32_t crates_ = 0;
    bool has_shot_ = false;
    std::vector<Flown> flights_;
    std::set<std::string> tried_;
    std::vector<Judged> kept_;
    std::vector<Judged> attacks_;
    std::optional<Judged> best_move_;
    std::optional<Judged> best_away_;
};

// The aimed shots of `items` taken out and aimed: each flown, toward the
// fight first, until `spent`; the nearest few
// refined a step of aim, power or fuse at a time while a step brings them
// nearer; then played out in full, the refined first and the flights
// within NEAR_SHOT after, so that the search judges a far shot on target
// rather than the first coarse try at it.
void aim_shots(const sim::MatchState& state, Turn turn, std::vector<std::vector<Candidate>>& items, Search& search,
               const std::function<bool()>& spent) {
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
    std::vector<Candidate> order = interleaved(std::move(shots));
    const std::vector<std::int32_t> flights = search.fly_all(order, spent);
    std::vector<Flown> flown;
    flown.reserve(flights.size());
    for (std::size_t index = 0; index < flights.size(); ++index) {
        flown.push_back({.candidate = std::move(order[index]), .closest = flights[index]});
    }

    std::ranges::stable_sort(flown, {}, &Flown::closest);
    const std::size_t times = search.ruled() ? RULED_FLIGHTS : 1;
    std::vector<Flown> refined;
    for (std::size_t index = 0; index < flown.size() && index < AIM_REFINED * times; ++index) {
        Flown best = flown[index];
        for (std::int32_t round = 0; round < AIM_ROUNDS && best.closest > ON_TARGET && !spent(); ++round) {
            std::optional<Flown> nearer;
            std::vector<Candidate> steps;
            for (Plan& plan : neighbours(best.candidate.plan)) {
                Candidate step = best.candidate;
                step.plan = std::move(plan);
                steps.push_back(std::move(step));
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
    played.reserve(refined.size() + (AIM_PLAYED * times));
    for (Flown& shot : refined) {
        played.push_back(std::move(shot.candidate));
    }

    for (std::size_t index = 0; index < flown.size() && index < AIM_PLAYED * times && flown[index].closest <= NEAR_SHOT;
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
                           wait_for_shot(NEXT_SHOT_FRAMES), wait(KEY_GAP), tap(Key::SPACE)},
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
    if (done.ended || !done.rehearsal->playing() || enemy.team == 0 || same_side(after, enemy.team, turn.team)) {
        return value;
    }

    // The reply is no part of the turn's record.
    Moment next = done.rehearsal->moment();
    next.record = nullptr;
    return value - (reply_cost(next, turn.team, most_frames - done.frames, &frames) / REPLY_DIVISOR);
}

}  // namespace

std::int64_t reply_cost(const Moment& at, std::uint32_t team, std::int64_t most_frames, std::int64_t* frames) {
    const Turn enemy = turn_of(at.state);
    const sim::Worm* const shooter = worm_of(at.state, enemy.team, enemy.worm);
    if (enemy.team == 0 || same_side(at.state, enemy.team, team) || shooter == nullptr) {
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
    const std::vector<std::size_t> sides = sides_of(at.state);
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

        const std::vector<std::int32_t> health_after = healths(done.rehearsal->state());
        const std::vector<std::int32_t> alive_after = alive_worms(done.rehearsal->state());
        std::int64_t cost = 0;
        for (std::size_t index = 0; index < sides.size(); ++index) {
            if (sides[index] == sides.at(team - 1)) {
                cost += OWN_POINT * std::int64_t{health[index] - health_after[index]};
                cost += OWN_KILLED * std::int64_t{alive[index] - alive_after[index]};
            }
        }

        worst = std::max(worst, cost);
    }

    return worst;
}

bool attacks_with(Weapon weapon) {
    // A crafted kind attacks as the weapon it is made after.
    switch (ids::crafted_from(weapon)) {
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

// The least a turn may be worth and be played with no look at skipping it:
// a worm of the team's own less than the way to the enemy costs as the turn
// starts, which a turn that stands still pays too.
std::int64_t least_worth(const sim::MatchState& from, Turn turn, const Taste& taste) {
    return std::min<std::int64_t>(way_value(from, turn, taste.lull), 0) - OWN_KILLED;
}

// The finalists of `search`, each weighed against the enemy's reply within
// the frames the search left; the best. The skipped turn is weighed with
// them only when none is worth more than a worm of the team's own.
Thought weighed(const Moment& from, Turn turn, const Search& search, std::vector<Judged> finalists,
                const ThinkOptions& options) {
    std::size_t tried = search.tried();
    std::int64_t frames = search.frames();
    if (finalists.front().value < least_worth(from.state, turn, options.taste) &&
        can_choose(from.state, turn.team, Weapon::SKIP_GO)) {
        // Judged however late: a skip chosen beats a turn stood idle.
        Search skip(from, turn, {.most_frames = MOST_REHEARSAL_FRAMES, .taste = options.taste, .rules = options.rules});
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

// Where the luck is guessed, or the hands miss, each finalist played with
// more lucks and misses and its value made their mean, so that a plan good
// only with the luck guessed first, or only for hands that never miss, is not
// chosen for it; what finalists() counts beside is no part of the mean. The
// best first again. A plan whose second play leaves the
// teams as its first did is left at that: chance has no say in it.
void guessed(const Moment& from, Turn turn, std::vector<Judged>& finalists, Search& search,
             const ThinkOptions& options) {
    const bool misses = options.misses && options.taste.difficulty != Difficulty::EXPERT;
    if (from.luck == 0 && !misses) {
        return;
    }

    const Spread spread = misses ? spread_of(options.taste.difficulty) : Spread{};
    const std::uint32_t guesses = (misses ? MISS_GUESSES : LUCK_GUESSES) - 1;
    const std::size_t count = finalists.size();
    std::vector<Before> before;
    before.reserve(count);
    for (const Judged& finalist : finalists) {
        before.push_back(before_of(from.state, finalist.candidate.weapon));
    }

    struct Guess {
        std::int64_t frames = 0;  // none for a guess there was no time for
        std::optional<std::int64_t> value;
        bool same = false;
    };

    // The first guess of each, then the second: a thought that runs out of
    // time has weighed them all alike.
    const std::vector<Guess> played =
        in_parallel<Guess>(count * guesses, options.workers, [&](std::size_t index) -> Guess {
            if ((options.stop != nullptr && options.stop->load()) ||
                (options.clock != nullptr && options.clock->ms_left() <= 0)) {
                return {};
            }

            const Judged& finalist = finalists[index % count];
            const auto draw = static_cast<std::uint32_t>(index / count) + 1;
            Moment other = from;
            other.luck = from.luck == 0 ? 0 : luck_after(from.luck, GUESS_DRAWS + draw);
            const Plan plan = missed(finalist.candidate.plan, spread, luck_after(GUESS_DRAWS, draw));
            const Rehearsed done = rehearse(other, plan, turn);
            if (done.stopped) {
                return {.frames = done.frames, .value = std::nullopt, .same = false};
            }

            // A turn that chance or a miss may make break a rule is worth
            // less than one that skips.
            return {.frames = done.frames,
                    .value = lawful(options.rules, done) ? judge_turn(finalist.candidate.weapon, before[index % count],
                                                                      done.rehearsal->state(), turn, options.taste) -
                                                               finalist.candidate.cost
                                                         : -OWN_KILLED,
                    .same = done.after == finalist.after};
        });

    for (std::size_t index = 0; index < count; ++index) {
        Judged& finalist = finalists[index];
        std::int64_t total = finalist.value - finalist.beside;
        std::int64_t weighed_plays = 1;
        for (std::uint32_t draw = 0; draw < guesses; ++draw) {
            const Guess& guess = played[(draw * count) + index];
            search.spent_elsewhere(guess.frames > 0 ? 1 : 0, guess.frames);
            if (!guess.value) {
                continue;
            }

            total += *guess.value;
            ++weighed_plays;
            // A plan whose second play leaves the teams' health as its first
            // did has no luck in it.
            if (!misses && draw == 0 && guess.same) {
                break;
            }
        }

        finalist.value = (total / weighed_plays) + finalist.beside;
    }

    std::ranges::stable_sort(finalists, std::greater{}, &Judged::value);
}

// A thought out of time with nothing to play: the nearest shots flown and
// the rough plans judged within RESCUE_FRAMES however late, the nearest
// first, then the turns that move; the finalists of those.
std::vector<Judged> rescued(const Moment& from, Turn turn, const ThinkOptions& options, Search& search) {
    Search rescue(from, turn, {.most_frames = RESCUE_FRAMES, .taste = options.taste, .rules = options.rules});
    for (const Search::Flown& flown : search.nearest_flights()) {
        Candidate shot = flown.candidate;
        rescue.judge(std::move(shot));
    }

    std::vector<std::vector<Candidate>> items = coarse_candidates(from.state, turn, options.taste);
    std::ranges::move(move_candidates(from.state, turn, options.taste), std::back_inserter(items));

    rescue.judge_all(interleaved(std::move(items)));

    search.spent_elsewhere(rescue.tried(), rescue.frames());
    return rescue.finalists();
}

// The crates `state`'s worms have taken since `from`.
[[nodiscard]] std::int64_t crates_since(const sim::MatchState& from, const sim::MatchState& state) {
    return std::max(crates_taken(state) - crates_taken(from), 0);
}

// Whether the way to `spot` takes the crate `rules` ask for.
[[nodiscard]] bool has_crate(const Spot& spot, const RuleSet& rules) {
    const TurnRecord* const record = spot.copy->record();
    return rules.crate != CrateFirst::NOT_ASKED && record != nullptr && !owes_crate(rules, *record);
}

// The best `most` of `spots` by `worth`, no two nearer than `spacing`, but
// for one beside an enemy worm.
template <typename Worth>
std::vector<const Spot*> picked_spots(std::span<const Spot> spots, std::size_t most, std::int32_t spacing,
                                      const Worth& worth) {
    std::vector<std::pair<std::int64_t, const Spot*>> order;
    order.reserve(spots.size());
    for (const Spot& spot : spots) {
        order.emplace_back(worth(spot), &spot);
    }

    std::ranges::stable_sort(order, [](const auto& one, const auto& other) { return one.first > other.first; });
    std::vector<const Spot*> best;
    for (const auto& [value, spot] : order) {
        if (best.size() == most) {
            break;
        }

        if (std::ranges::none_of(best, [spot, spacing](const Spot* taken) {
                return taken->beside == spot->beside &&
                       distance(taken->at, spot->at) < (spot->beside ? BESIDE_ACROSS : spacing);
            })) {
            best.push_back(spot);
        }
    }

    return best;
}

// The places found but for the first, where the worm stands.
std::span<const Spot> elsewhere(const Reach& found) {
    return std::span(found.spots).subspan(std::min<std::size_t>(found.spots.size(), 1));
}

// How good a place `spot` is to attack from: beside an enemy worm, where a
// blow knocks it off the map; with one in clear sight, and near; a crate
// taken on the way; soon there.
std::int64_t attack_worth(const sim::MatchState& from, const Spot& spot, Turn turn) {
    constexpr std::int64_t BESIDE = 500;
    constexpr std::int64_t SEEN_FIRST = 200;
    constexpr std::int64_t SEEN_MORE = 50;
    constexpr std::int32_t BEST_RANGE = 180;
    constexpr std::int64_t RANGE_DIVISOR = 4;
    constexpr std::int64_t TIME_DIVISOR = 6;
    const sim::MatchState& state = spot.copy->state();
    std::int64_t value = spot.beside ? BESIDE : 0;
    bool seen = false;
    std::int32_t least = EXPOSED_RANGE;
    for (const Place enemy : enemies(state, turn.team)) {
        const std::int32_t away = distance(spot.at, enemy);
        least = std::min(least, away);
        if (away < EXPOSED_RANGE && clear_between(state, spot.at, enemy)) {
            value += seen ? SEEN_MORE : SEEN_FIRST;
            seen = true;
        }
    }

    return value + (CRATE_VALUE * crates_since(from, state)) - (std::abs(least - BEST_RANGE) / RANGE_DIVISOR) -
           (spot.frames / TIME_DIVISOR) - spot.cost;
}

// The enemy worms in clear sight of `at` within a gun's range, the nearest
// first.
std::vector<Place> in_sight(const sim::MatchState& state, Turn turn, Place at) {
    std::vector<Place> seen;
    for (const Place enemy : enemies(state, turn.team)) {
        if (distance(at, enemy) <= GUN_RANGE && clear_between(state, at, enemy)) {
            seen.push_back(enemy);
        }
    }

    std::ranges::stable_sort(seen, {}, [at](Place enemy) { return distance(at, enemy); });
    return seen;
}

// Those of the worms in clear sight of `place` (in_sight()) that the rules
// let the turn hurt.
std::vector<Place> fair_in_sight(const Spot& place, Turn turn, const RuleSet& rules) {
    const sim::MatchState& state = place.copy->state();
    std::vector<Place> seen = in_sight(state, turn, place.at);
    if (const TurnRecord* const record = place.copy->record(); record != nullptr) {
        const std::vector<Place> fair = fair_places(rules, *record, state);
        std::erase_if(seen, [&fair](Place at) {
            return std::ranges::none_of(fair, [at](Place one) { return one.x == at.x && one.y == at.y; });
        });
    }

    return seen;
}

// Whether the rules let the worm attack with `weapon` from `place`, where it
// stands.
bool may_attack_from(const Spot& place, const RuleSet& rules, Weapon weapon) {
    const TurnRecord* const record = place.copy->record();
    return record == nullptr || may_attack(rules, *record, place.copy->state(), weapon, false);
}

// Whether `plan` walks before it fires: a place reached needs no walk more.
bool walks_first(const Plan& plan) {
    for (const Step& step : plan.steps) {
        if (step.key == Key::SPACE) {
            return false;
        }

        if (step.what == Do::HOLD && is_arrow(step.key)) {
            return true;
        }
    }

    return false;
}

// The launcher and the thrown bomb whose shots are flown from the places:
// the Bazooka and the Grenade, or the first the team has that fly as they
// do.
std::vector<Weapon> flown_kinds(const sim::MatchState& state, Turn turn) {
    std::vector<Weapon> kinds;
    std::set<sim::AimedType> types;
    const auto add = [&](Weapon weapon) {
        if (attacks_with(weapon) && can_choose(state, turn.team, weapon) && use_of(state, weapon) == Use::CHARGED &&
            types.insert(sim::aimed_type(sim::weapon_def(state.setup, weapon))).second) {
            kinds.push_back(weapon);
        }
    };
    add(Weapon::BAZOOKA);
    add(Weapon::GRENADE);
    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        add(sim::weapon_kind(kind));
    }

    return kinds;
}

// The attacks from `place` (picked_spots()): the shots to aim on flights,
// each toward the enemy, into `shots`; and into `blows` the guns at the
// nearest worms in sight, and beside an enemy worm the weapons used where
// the worm stands or set down there, varied() by `draw`; none the rules
// forbid from there.
void attacks_from(const std::shared_ptr<const Spot>& place, Turn turn, const RuleSet& rules, std::uint32_t draw,
                  std::vector<std::vector<Candidate>>& shots, std::vector<std::vector<Candidate>>& blows) {
    const sim::MatchState& state = place->copy->state();
    const std::int32_t toward = way_to_fight(state, turn);
    const auto candidate = [&place](Plan&& plan, Weapon weapon, Use use) {
        return Candidate{.plan = std::move(plan), .weapon = weapon, .use = use, .at = place, .cost = place->cost};
    };
    for (const Weapon weapon : flown_kinds(state, turn)) {
        if (!may_attack_from(*place, rules, weapon)) {
            continue;
        }

        std::vector<Candidate>& flown = shots.emplace_back();
        for (Plan& plan : rough_plans(weapon, Use::CHARGED, state, turn, draw)) {
            if (way_of(plan) == toward) {
                flown.push_back(candidate(std::move(plan), weapon, Use::CHARGED));
            }
        }
    }

    const std::vector<Place> seen = fair_in_sight(*place, turn, rules);
    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        const Weapon weapon = sim::weapon_kind(kind);
        if (!attacks_with(weapon) || !can_choose(state, turn.team, weapon) || !may_attack_from(*place, rules, weapon)) {
            continue;
        }

        const Use use = use_of(state, weapon);
        std::vector<Candidate> plans;
        if (use == Use::SHOT && !seen.empty()) {
            const Place target = seen.front();
            Plan gun = coarse_plans(weapon, use, state, turn).front();
            for (const std::int32_t off : {0, -GUN_STEP, GUN_STEP}) {
                const std::int32_t degrees = degrees_at(place->at, target) + off;
                for (Step& step : gun.steps) {
                    step.a = step.what == Do::FACE  ? (target.x < place->at.x ? -1 : 1)
                             : step.what == Do::AIM ? AIM_LEVEL + (degrees * AIM_DEGREE)
                                                    : step.a;
                }

                gun.words = std::format("at the worm at {} {}, aim {:+}°", target.x, target.y, degrees);
                plans.push_back(candidate(Plan(gun), weapon, use));
            }
        } else if ((use == Use::IN_PLACE || use == Use::PLACED) && place->beside) {
            for (Plan& plan : rough_plans(weapon, use, state, turn, draw)) {
                if (way_of(plan) == toward && !walks_first(plan)) {
                    plans.push_back(candidate(std::move(plan), weapon, use));
                }
            }
        }

        if (!plans.empty()) {
            blows.push_back(std::move(plans));
        }
    }
}

// The attacks of `search` that fly, each tried with the other weapons that
// fly as its own does: the aim that finds the mark with a Bazooka or a
// Grenade nearly does with those.
std::vector<Candidate> other_kinds(const sim::MatchState& state, Turn turn, const Search& search) {
    std::vector<Candidate> others;
    for (const Judged& attack : search.attacks()) {
        if (attack.candidate.use != Use::CHARGED) {
            continue;
        }

        const sim::AimedType type = sim::aimed_type(sim::weapon_def(state.setup, attack.candidate.weapon));
        for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
            const Weapon weapon = sim::weapon_kind(kind);
            if (weapon == attack.candidate.weapon || !attacks_with(weapon) || !can_choose(state, turn.team, weapon) ||
                use_of(state, weapon) != Use::CHARGED ||
                sim::aimed_type(sim::weapon_def(state.setup, weapon)) != type) {
                continue;
            }

            Candidate other = attack.candidate;
            other.weapon = weapon;
            for (Step& step : other.plan.steps) {
                if (step.what == Do::SELECT && step.weapon == attack.candidate.weapon) {
                    step.weapon = weapon;
                }
            }

            others.push_back(std::move(other));
        }
    }

    return others;
}

// The turns that go to a place and stay there: for cover, for a shot next
// turn, for a crate or nearer the fight. Staying where the worm stands is
// none of them.
std::vector<Candidate> place_moves(const sim::MatchState& from, Turn turn, const RuleSet& rules, const Reach& found) {
    std::vector<Candidate> moves;
    for (const Spot* const spot :
         picked_spots(elsewhere(found), MOST_PLACES, PLACE_SPACING, [&from, &rules, turn](const Spot& at) {
             return position_value(at.copy->state(), turn) + (CRATE_VALUE * crates_since(from, at.copy->state())) -
                    at.cost + (has_crate(at, rules) ? CRATE_VALUE : 0);
         })) {
        moves.push_back({.plan = skip_after(from, turn, {.steps = {}, .words = "stay there"}),
                         .weapon = Weapon::SKIP_GO,
                         .use = Use::IN_PLACE,
                         .moves = true,
                         .at = std::make_shared<const Spot>(*spot),
                         .cost = spot->cost});
    }

    return moves;
}

// The vehicles and mounted guns the worm can get to, each used from the place
// soonest reached beside it: their shells to aim into `shots`, the rest into
// `blows`.
void vehicle_attacks(const Moment& from, Turn turn, const Reach& found, std::vector<std::vector<Candidate>>& shots,
                     std::vector<std::vector<Candidate>>& blows) {
    const auto add = [&](const std::shared_ptr<const Spot>& place, const sim::MatchState& state) {
        std::vector<Candidate> aimed_ones;
        std::vector<Candidate> others;
        for (VehiclePlan& made : vehicle_plans(state, turn)) {
            (made.use == Use::SHOT ? aimed_ones : others)
                .push_back({.plan = std::move(made.plan),
                            .weapon = made.weapon,
                            .use = made.use,
                            .at = place,
                            .cost = place == nullptr ? 0 : place->cost});
        }

        for (auto [plans, all] : {std::pair{&aimed_ones, &shots}, std::pair{&others, &blows}}) {
            if (!plans->empty()) {
                all->push_back(std::move(*plans));
            }
        }
    };
    if (vehicle_ridden(from.state, turn) != nullptr) {
        add(nullptr, from.state);
        return;
    }

    std::vector<std::pair<sim::ObjectId, const Spot*>> soonest;
    for (const Spot& spot : found.spots) {
        const sim::ObjectId id = vehicle_to_take(spot.copy->state(), turn);
        if (id == sim::NO_OBJECT) {
            continue;
        }

        const auto known = std::ranges::find(soonest, id, &std::pair<sim::ObjectId, const Spot*>::first);
        if (known == soonest.end()) {
            soonest.emplace_back(id, &spot);
        } else if (spot.frames < known->second->frames) {
            known->second = &spot;
        }
    }

    for (const auto& [id, spot] : soonest) {
        // Where the worm stands takes no way there.
        add(spot->steps.empty() ? nullptr : std::make_shared<const Spot>(*spot), spot->copy->state());
    }
}

// The best attacks played on: from where each leaves the worm, with the
// hands at rest, the places it can walk or jump to in the time it has left,
// and the attack judged with a retreat to the best covered few of them.
// `done` holds the attacks played on already, which it leaves alone.
void retreat(const Moment& from, Turn turn, Search& search, const ThinkOptions& options, std::set<std::string>& done) {
    const bool vehicles = options.vehicles && !search.ruled();
    std::vector<Judged> attacks = search.finalists();
    std::erase_if(attacks, [&done](const Judged& one) {
        return one.candidate.moves || done.contains(key_of(one.candidate.plan));
    });
    if (attacks.size() > RETREATED) {
        attacks.resize(RETREATED);
    }

    for (const Judged& one : attacks) {
        done.insert(key_of(one.candidate.plan));
    }

    for (std::size_t index = 0; index < attacks.size() && !search.spent(); ++index) {
        const Judged& attack = attacks[index];
        Rehearsal copy(from);
        Hands hands(attack.candidate.plan, turn);
        std::int64_t frames = 0;
        while (!hands.idle() && frames < MOST_REHEARSAL_FRAMES) {
            copy.frame(hands);
            ++frames;
        }

        // Out of a mounted gun once it is done, which is no cover.
        std::vector<Step> played = attack.candidate.plan.steps;
        if (const sim::Vehicle* const at = vehicle_ridden(copy.state(), turn);
            at != nullptr && sim::mounted_gun(at->block.kind)) {
            const std::array<Step, 3> leaving{wait_for_shot(NEXT_SHOT_FRAMES), tap(Key::E), wait(KEY_GAP)};
            Hands out({.steps = {leaving.begin(), leaving.end()}, .words = {}}, turn);
            while (!out.idle() && frames < MOST_REHEARSAL_FRAMES) {
                copy.frame(out);
                ++frames;
            }

            played.insert(played.end(), leaving.begin(), leaving.end());
        }

        search.took(1, frames);
        // Each attack's share of what the stage has left.
        const std::int64_t begun = search.progress();
        const auto until = begun + ((HUNDREDTHS - begun) / static_cast<std::int64_t>(attacks.size() - index + 1));
        const Reach found =
            reach(copy.moment(), turn,
                  {.longest = LONGEST_RETREAT,
                   .travels = false,
                   .enough = [&search, until](std::int64_t more) { return search.progress(more) >= until; },
                   .workers = options.workers,
                   .rules = options.rules});
        search.took(found.tried, found.frames);
        if (found.spots.empty()) {
            continue;
        }

        const auto cover = [turn](const Spot& spot) { return cover_value(spot.copy->state(), turn); };
        const std::int64_t stands = cover(found.spots.front());
        std::vector<Candidate> retreats;
        const auto go = [&](const Spot& spot, std::span<const Step> after, std::string_view words) {
            Spot whole_way = spot;
            whole_way.steps = played;
            whole_way.steps.insert(whole_way.steps.end(), spot.steps.begin(), spot.steps.end());
            whole_way.steps.insert(whole_way.steps.end(), after.begin(), after.end());
            whole_way.words = std::format("{}; then to cover, {}{}", attack.candidate.plan.words, spot.words, words);
            Candidate leaving{.plan = {},
                              .weapon = attack.candidate.weapon,
                              .use = attack.candidate.use,
                              .cost = attack.candidate.cost};
            // Nothing watched the walker on the way to the spot: the hands may
            // set it off before the worm is there, so all of it is played.
            if (std::ranges::contains(played, Do::WATCH, &Step::what)) {
                leaving.plan = {.steps = std::move(whole_way.steps), .words = std::move(whole_way.words)};
            } else {
                leaving.at = std::make_shared<const Spot>(std::move(whole_way));
            }

            retreats.push_back(std::move(leaving));
            done.insert(key_of(whole(retreats.back())));
        };
        for (const Spot* const spot : picked_spots(found.spots, RETREAT_PLACES, RETREAT_SPACING, cover)) {
            if (cover(*spot) > stands) {
                go(*spot, {}, "");
            }
        }

        // Or into a vehicle, the one soonest reached: it takes half of what
        // hits it, and nothing knocks its worm away.
        const Spot* by_vehicle = nullptr;
        for (const Spot& spot : found.spots) {
            const sim::ObjectId id = vehicle_to_take(spot.copy->state(), turn);
            if (id != sim::NO_OBJECT &&
                !sim::mounted_gun(spot.copy->state().objects.get<sim::Vehicle>(id).block.kind) &&
                (by_vehicle == nullptr || spot.frames < by_vehicle->frames)) {
                by_vehicle = &spot;
            }
        }

        if (vehicles && by_vehicle != nullptr) {
            go(*by_vehicle, std::array{tap(Key::E), wait(KEY_GAP)}, ", into a vehicle");
        }

        search.judge_all(std::move(retreats));
    }
}

// The aim `plan` fires at, in degrees; none for a plan that takes none.
std::optional<std::int32_t> aim_of(const Plan& plan) {
    const auto aims = std::ranges::find(plan.steps, Do::AIM, &Step::what);
    return aims == plan.steps.end() ? std::nullopt : std::optional((aims->a - AIM_LEVEL) / AIM_DEGREE);
}

// How far from the worm a rough plan's weapon may hurt another: what is set
// down and stays, what walks or flies off, and what strikes at arm's length.
std::int32_t range_of(const Candidate& candidate) {
    constexpr std::int32_t WALKS_OFF = 600;
    constexpr std::int32_t SET_DOWN = 200;
    constexpr std::int32_t STRIKES = 150;
    switch (candidate.use) {
    case Use::FLIER:
        return 2 * WALKS_OFF;
    case Use::PLACED:
        return candidate.weapon == Weapon::DYNAMITE ? SET_DOWN : WALKS_OFF;
    case Use::MINE:
        return SET_DOWN;
    case Use::IN_PLACE:
        return candidate.weapon == Weapon::KAMIKAZE ? WALKS_OFF : STRIKES;
    default:
        return std::numeric_limits<std::int32_t>::max();
    }
}

// Whether the rough plan `candidate` may hurt an enemy worm from `at`: one
// the way it goes and within its range, and for a gun one in sight near its
// line. `seen` is in_sight() of the worm there.
bool may_hurt(const Candidate& candidate, const std::vector<Place>& others, const std::vector<Place>& seen, Place at) {
    // An enemy worm nearly above or below is either way.
    constexpr std::int32_t EITHER_WAY = 30;
    const std::int32_t way = way_of(candidate.plan);
    const auto ahead = [way, at](Place enemy) { return (enemy.x - at.x) * way >= -EITHER_WAY; };
    if (candidate.use == Use::SHOT) {
        const std::optional<std::int32_t> aim = aim_of(candidate.plan);
        return std::ranges::any_of(seen, [&](Place enemy) {
            return ahead(enemy) && (!aim || std::abs(*aim - degrees_at(at, enemy)) <= ROUGH_GUN_DEGREES);
        });
    }

    const std::int32_t range = range_of(candidate);
    return std::ranges::any_of(others, [&](Place enemy) { return ahead(enemy) && distance(at, enemy) <= range; });
}

// The rough plans of `items` in the order to judge them: taken in turn from
// each item, those that may hurt an enemy worm and the turns that only move
// first, and then the rest.
std::vector<Candidate> likely_first(const sim::MatchState& state, Turn turn,
                                    std::vector<std::vector<Candidate>>&& items) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr) {
        return interleaved(std::move(items));
    }

    const Place at = place_of(*worm);
    const std::vector<Place> others = enemies(state, turn.team);
    const std::vector<Place> seen = in_sight(state, turn, at);
    std::vector<std::vector<Candidate>> rest;
    for (std::vector<Candidate>& item : items) {
        const auto unlikely = std::ranges::stable_partition(
            item, [&](const Candidate& one) { return one.moves || may_hurt(one, others, seen, at); });
        rest.emplace_back(std::make_move_iterator(unlikely.begin()), std::make_move_iterator(unlikely.end()));
        item.erase(unlikely.begin(), unlikely.end());
    }

    std::vector<Candidate> order = interleaved(std::move(items));
    std::ranges::move(interleaved(std::move(rest)), std::back_inserter(order));
    return order;
}

// The best attacks tuned, a step at a time, until `enough` or no step
// betters them.
void tune(Search& search, const std::function<bool()>& enough) {
    while (!enough()) {
        Judged* const next = search.untuned();
        if (next == nullptr) {
            break;
        }

        next->tuned = true;
        const Candidate base = next->candidate;
        std::vector<Candidate> tries;
        for (Plan& plan : neighbours(base.plan)) {
            Candidate tuned = base;
            tuned.plan = std::move(plan);
            tries.push_back(std::move(tuned));
        }

        search.judge_all(std::move(tries), enough);
    }
}

// What the search ends with, `rough` its rough plans: the best attacks
// tuned, and a retreat for the best; then whatever is left.
void finish(const Moment& from, Turn turn, Search& search, const ThinkOptions& options,
            const std::vector<Candidate>& rough) {
    const auto until = [&search](std::int64_t hundredths) {
        return [&search, hundredths] { return search.spent() || search.progress() >= hundredths; };
    };
    tune(search, until(TUNE_UNTIL));
    std::set<std::string> retreated;
    retreat(from, turn, search, options, retreated);
    // What is left goes to the rough plans not reached, and to tuning the
    // better ones among them and finding those their retreats.
    while (!until(LEFTOVER_UNTIL)()) {
        const std::size_t tried = search.tried();
        tune(search, until(LEFTOVER_UNTIL));
        search.judge_all(std::vector(rough), until(std::min(search.progress() + LEFTOVER_STEP, LEFTOVER_UNTIL)));
        if (search.tried() == tried) {
            break;
        }
    }

    retreat(from, turn, search, options, retreated);
    tune(search, until(HUNDREDTHS));
}

// The plans tried within the search's frames: where the worm can get to, the
// shots from where it stands, every other item, those that may hurt someone
// first, the shots and blows from the best places it can get to, the best of
// all of them tuned, and a retreat for the best; then whatever is left.
void search_turn(const Moment& from, Turn turn, Search& search, const ThinkOptions& options) {
    const auto until = [&search](std::int64_t hundredths) {
        return [&search, hundredths] { return search.spent() || search.progress() >= hundredths; };
    };
    const std::int32_t time = from.state.objects.get<sim::Manager>(from.state.objects.root()).turn.turn_time_left_ms /
                              static_cast<std::int32_t>(FRAME_MS);
    const bool travels =
        std::ranges::any_of(std::array{Weapon::NINJA_ROPE, Weapon::JET_PACK, Weapon::PARACHUTE, Weapon::BUNGEE},
                            [&from, turn](Weapon tool) { return can_choose(from.state, turn.team, tool); });
    const Reach found = reach(from, turn,
                              {.longest = std::clamp(time - ATTACK_FRAMES, 0, LONGEST_WAY),
                               .travels = travels,
                               .enough =
                                   [&search, &options, travels](std::int64_t more) {
                                       return (options.stop != nullptr && options.stop->load()) ||
                                              search.progress(more) >= (travels ? REACH_TRAVELS_UNTIL : REACH_UNTIL);
                                   },
                               .workers = options.workers,
                               .rules = options.rules,
                               .vehicles = options.vehicles});
    search.took(found.tried, found.frames);

    std::vector<std::vector<Candidate>> items = coarse_candidates(from.state, turn, options.taste);
    aim_shots(from.state, turn, items, search, until(AIM_UNTIL));

    // The community's schemes, whose rules a turn may keep to, know no
    // vehicles.
    std::vector<std::vector<Candidate>> shells;
    std::vector<std::vector<Candidate>> driven;
    if (options.vehicles && from.state.setup.bt.vehicles.any() && !search.ruled()) {
        vehicle_attacks(from, turn, found, shells, driven);
    }

    const bool vehicles = !shells.empty() || !driven.empty();
    if (vehicles) {
        aim_shots(from.state, turn, shells, search, until(SHELLS_UNTIL));
        search.judge_all(interleaved(std::move(driven)), until(VEHICLES_UNTIL));
    }

    items.push_back(place_moves(from.state, turn, options.rules, found));
    std::ranges::move(move_candidates(from.state, turn, options.taste), std::back_inserter(items));
    const std::vector<Candidate> rough = likely_first(from.state, turn, std::move(items));
    const std::int64_t rough_until = vehicles ? ROUGH_VEHICLES_UNTIL : ROUGH_UNTIL;
    search.judge_all(std::vector(rough), until(rough_until));

    std::vector<std::vector<Candidate>> shots;
    std::vector<std::vector<Candidate>> blows;
    // Where the worm stands has been tried.
    for (const Spot* const spot :
         picked_spots(elsewhere(found), MOST_PLACES, PLACE_SPACING,
                      [&from, turn](const Spot& at) { return attack_worth(from.state, at, turn); })) {
        attacks_from(std::make_shared<const Spot>(*spot), turn, options.rules,
                     variation(from.state, turn, options.taste), shots, blows);
    }

    search.judge_all(interleaved(std::move(blows)), until((rough_until + PLACES_AIM_UNTIL) / 2));
    aim_shots(from.state, turn, shots, search, until(PLACES_AIM_UNTIL));
    search.judge_all(other_kinds(from.state, turn, search), until(PLACES_UNTIL));

    finish(from, turn, search, options, rough);
}

// The rope's turns from each of `places`, or from where the worm stands with
// none, within `most_frames` for all of them: each place's throws shared out
// between a few searches, so that the workers have their hands full. The
// plans they find are judged, and the places they stand the worm at with its
// crate taken given back.
std::vector<std::shared_ptr<const Spot>> rope_from(const Moment& from, Turn turn, Search& search,
                                                   const ThinkOptions& options,
                                                   const std::vector<std::shared_ptr<const Spot>>& places,
                                                   std::int64_t most_frames) {
    if (most_frames <= 0) {
        return {};
    }

    const std::size_t starts = std::max<std::size_t>(places.size(), 1);
    const std::size_t shares = std::max<std::size_t>(ROPE_SEARCHES / starts, 1);
    const std::size_t count = starts * shares;
    const auto place_of_search = [&places, shares](std::size_t index) {
        return places.empty() ? nullptr : places[index / shares];
    };
    std::vector<RopeTurns> found = in_parallel<RopeTurns>(count, options.workers, [&](std::size_t index) {
        const std::shared_ptr<const Spot> place = place_of_search(index);
        return rope_turns(place == nullptr ? from : place->copy->moment(), turn,
                          {.most_frames = most_frames / static_cast<std::int64_t>(count),
                           .stop = options.stop,
                           .taste = options.taste,
                           .rules = options.rules,
                           .throws_from = index % shares,
                           .throws_of = shares});
    });
    std::vector<Candidate> roped;
    std::vector<std::shared_ptr<const Spot>> taken;
    for (std::size_t index = 0; index < count; ++index) {
        RopeTurns& ropes = found[index];
        const std::shared_ptr<const Spot> place = place_of_search(index);
        search.took(ropes.tried, ropes.frames);
        for (Plan& plan : ropes.plans) {
            roped.push_back({.plan = std::move(plan),
                             .weapon = Weapon::NINJA_ROPE,
                             .use = Use::ROPE,
                             .moves = true,
                             .at = place,
                             .cost = place == nullptr ? 0 : place->cost});
        }

        for (Spot& spot : ropes.taken) {
            // The whole way there, from where the worm stands.
            if (place != nullptr) {
                spot.steps.insert(spot.steps.begin(), place->steps.begin(), place->steps.end());
                spot.words = std::format("{}; {}", place->words, spot.words);
                spot.frames += place->frames;
                spot.cost += place->cost;
            }

            taken.push_back(std::make_shared<const Spot>(std::move(spot)));
        }
    }

    search.judge_all(std::move(roped));
    return taken;
}

// The plans tried where the rules ask for a crate first: where the worm can
// get to, on its feet or by rope, and which of those ways take a crate; the
// turns that only move, those for a crate among them; and then, from the best
// places with the crate taken, the shots and blows and the rope's turns.
void search_crate_first(const Moment& from, Turn turn, Search& search, const ThinkOptions& options) {
    // The next `hundredths` of the search.
    const auto next = [&search](std::int64_t hundredths) {
        const std::int64_t until = search.progress() + hundredths;
        return [&search, until] { return search.spent() || search.progress() >= until; };
    };
    const std::int32_t time = from.state.objects.get<sim::Manager>(from.state.objects.root()).turn.turn_time_left_ms /
                              static_cast<std::int32_t>(FRAME_MS);
    Reach found = reach(from, turn,
                        {.longest = std::clamp(time - CRATE_ATTACK_FRAMES, 0, LONGEST_WAY),
                         .travels = true,
                         .enough =
                             [&search, &options](std::int64_t more) {
                                 return (options.stop != nullptr && options.stop->load()) ||
                                        search.progress(more) >= CRATE_REACH_UNTIL;
                             },
                         .workers = options.workers,
                         .rules = options.rules});
    search.took(found.tried, found.frames);
    // Staying where the worm stands is no way to a crate.
    std::vector<std::shared_ptr<const Spot>> taken;
    if (options.rope) {
        taken = rope_from(from, turn, search, options, {}, search.frames_left() / CRATE_ROPE_SHARE);
    }

    const bool on_foot =
        std::ranges::any_of(found.spots, [&options](const Spot& spot) { return has_crate(spot, options.rules); });
    std::vector<std::vector<Candidate>> items;
    items.push_back(place_moves(from.state, turn, options.rules, found));
    std::ranges::move(move_candidates(from.state, turn, options.taste), std::back_inserter(items));
    std::erase_if(items, [](const std::vector<Candidate>& moves) { return moves.empty(); });
    const std::vector<Candidate> rough = likely_first(from.state, turn, std::move(items));
    search.judge_all(std::vector(rough), next(on_foot || !taken.empty() ? CRATE_FOUND_MOVES : CRATE_MOVES));

    // With no way to a crate yet, the rope is thrown from the places nearest
    // one.
    if (options.rope && taken.empty() && !on_foot) {
        const WayField to_crate(from.state, crates_asked_for(from.state, options.rules.crate));
        std::vector<std::shared_ptr<const Spot>> nearest_ones;
        for (const Spot* const spot :
             picked_spots(elsewhere(found), ROPE_PLACES, PLACE_SPACING,
                          [&to_crate](const Spot& at) { return -std::int64_t{to_crate.from(at.at)}; })) {
            nearest_ones.push_back(std::make_shared<const Spot>(*spot));
        }

        if (!nearest_ones.empty()) {
            taken = rope_from(from, turn, search, options, nearest_ones, search.frames_left() / 2);
        }
    }

    for (const std::shared_ptr<const Spot>& spot : taken) {
        found.spots.push_back(*spot);
    }

    std::erase_if(found.spots, [&options](const Spot& spot) { return !has_crate(spot, options.rules); });
    std::vector<std::shared_ptr<const Spot>> places;
    std::vector<std::vector<Candidate>> shots;
    std::vector<std::vector<Candidate>> blows;
    for (const Spot* const spot :
         picked_spots(std::span<const Spot>(found.spots), MOST_PLACES, PLACE_SPACING,
                      [&from, turn](const Spot& at) { return attack_worth(from.state, at, turn); })) {
        places.push_back(std::make_shared<const Spot>(*spot));
        attacks_from(places.back(), turn, options.rules, variation(from.state, turn, options.taste), shots, blows);
    }

    search.judge_all(interleaved(std::move(blows)), next(CRATE_BLOWS));
    aim_shots(from.state, turn, shots, search, next(options.rope ? CRATE_SHOTS_ROPING : CRATE_SHOTS));
    if (options.rope && !places.empty()) {
        places.resize(std::min(places.size(), ROPE_PLACES));
        rope_from(from, turn, search, options, places, search.frames_left() * CRATE_SWINGS_SHARE / HUNDREDTHS);
    }

    finish(from, turn, search, options, rough);
}

// Whether the worm of `turn` stands still with its turn going on.
[[nodiscard]] bool at_rest(const sim::MatchState& state, Turn turn) {
    const WormState now = state_of(state, turn.team, turn.worm);
    return playing_team(state) == turn.team && (now == WormState::IDLE || now == WormState::AIMING);
}

// Whether the teams' health `after` one turn is as good for `turn`'s side as
// after `other`.
[[nodiscard]] bool as_good(const sim::MatchState& state, Turn turn, std::span<const std::int32_t> after,
                           std::span<const std::int32_t> other) {
    const std::vector<std::size_t> sides = sides_of(state);
    std::int64_t better = 0;
    for (std::size_t team = 0; team < after.size() && team < other.size(); ++team) {
        const std::int64_t more = std::int64_t{after[team]} - other[team];
        better += sides[team] == sides[turn.team - 1] ? more : -more;
    }

    return better >= 0;
}

// The turn think() chooses, its keys as quick as the hands go.
Thought quick_thought(const Moment& from, Turn turn, const ThinkOptions& options) {
    const bool easy = options.taste.difficulty == Difficulty::EASY;
    const bool replies = options.weigh_replies && !easy;
    ThinkOptions searching = options;
    searching.most_frames = replies ? options.most_frames - (options.most_frames / REPLY_SHARE) : options.most_frames;
    searching.most_frames = easy ? options.most_frames / EASY_FRAMES : searching.most_frames;
    // With a clock, the search leaves the rope's share of the time and the
    // end's.
    // Where the rules ask for a crate first, the rope is how the worm gets to
    // one and, by most, how it attacks: its turns are part of the search, on
    // Easy too, and have their share of the frames there.
    const bool crate_first = from.record != nullptr && owes_crate(options.rules, *from.record);
    const bool ropes_too = options.rope && !easy && !crate_first;
    searching.most_frames += crate_first && options.rope ? searching.most_frames / ROPE_SHARE : 0;
    const std::int64_t had_ms = options.clock == nullptr ? 0 : options.clock->ms_left();
    const std::int64_t end_ms = had_ms / END_SHARE;
    Search search(from, turn, searching, end_ms + (ropes_too ? had_ms / ROPE_SHARE : 0));
    if (crate_first) {
        search_crate_first(from, turn, search, options);
    } else {
        search_turn(from, turn, search, options);
    }

    // The rope's turns last, with frames of their own: a thought stopped
    // before its end loses them rather than the weapons' plans. The best
    // of them are weighed with the plans the search kept.
    const std::int64_t rope_frames = std::min(options.most_frames / ROPE_SHARE, search.frames_in_time(end_ms));
    if (ropes_too && rope_frames > 0) {
        // Shared between a few searches, as the pace the frames are reckoned
        // by is all the workers': one search alone would run on through the
        // time the end needs.
        const std::vector<RopeTurns> searches =
            in_parallel<RopeTurns>(ROPE_SEARCHES, options.workers, [&](std::size_t index) {
                return rope_turns(
                    from, turn,
                    {.most_frames = rope_frames / static_cast<std::int64_t>(ROPE_SEARCHES),
                     .stop = options.stop,
                     .enough = [&options,
                                end_ms] { return options.clock != nullptr && options.clock->ms_left() <= end_ms; },
                     .taste = options.taste,
                     .rules = options.rules,
                     .throws_from = index,
                     .throws_of = ROPE_SEARCHES});
            });
        std::vector<Candidate> roped;
        for (const RopeTurns& ropes : searches) {
            search.spent_elsewhere(ropes.tried, ropes.frames);
            for (const Plan& plan : ropes.plans) {
                roped.push_back({.plan = plan, .weapon = Weapon::NINJA_ROPE, .use = Use::ROPE, .moves = true});
            }
        }

        search.allow(static_cast<std::int64_t>(roped.size()) * MOST_REHEARSAL_FRAMES);
        search.judge_all(std::move(roped));
    }

    std::vector<Judged> finalists = search.finalists();
    if (finalists.empty()) {
        finalists = rescued(from, turn, options, search);
    }

    guessed(from, turn, finalists, search, options);
    if (!finalists.empty() && finalists.front().reasonable && finalists.front().value < 0) {
        std::vector<Judged> others = search.besides_attacks();
        guessed(from, turn, others, search, options);
        std::ranges::move(others, std::back_inserter(finalists));
        std::ranges::stable_sort(finalists, std::greater{}, &Judged::value);
    }

    if (replies && !finalists.empty()) {
        return weighed(from, turn, search, std::move(finalists), options);
    }

    // Nothing to do, or nothing that does not cost the team more than a worm
    // of its own: the turn is skipped.
    const Judged* const best = finalists.empty() ? nullptr : &finalists.front();
    if ((best == nullptr || best->value < least_worth(from.state, turn, options.taste)) &&
        can_choose(from.state, turn.team, Weapon::SKIP_GO)) {
        // Judged however late: a skip chosen beats a turn stood idle.
        Search skip(from, turn, {.most_frames = MOST_REHEARSAL_FRAMES, .taste = options.taste, .rules = options.rules});
        skip.judge({.plan = skip_plan(), .weapon = Weapon::SKIP_GO, .use = Use::IN_PLACE});
        if (!skip.kept().empty() && (best == nullptr || skip.kept().front().value - STUCK_VALUE > best->value)) {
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

// quick_thought() for a worm that starts its turn in a vehicle, as it may have
// ended its last: it climbs out first, so that every item it has is thought of
// with the vehicle among them. Where it can't, as over water, or where what it
// finds is to climb in again and that goes as well without climbing out, the
// turn is played from its seat.
Thought seated_thought(const Moment& from, Turn turn, const ThinkOptions& options) {
    if (!options.vehicles || vehicle_ridden(from.state, turn) == nullptr) {
        return quick_thought(from, turn, options);
    }

    const std::vector<Step> out{tap(Key::E), wait(KEY_GAP * 2)};
    Rehearsal copy(from);
    Hands hands({.steps = out, .words = {}}, turn);
    std::int32_t frames = 0;
    while (!hands.idle() && frames < MOST_REHEARSAL_FRAMES) {
        copy.frame(hands);
        ++frames;
    }

    // On its feet and at rest, or falling from where the vehicle was.
    if (!at_rest(copy.state(), turn)) {
        return quick_thought(from, turn, options);
    }

    Thought thought = quick_thought(copy.moment(), turn, options);
    thought.frames += frames;
    std::vector<Step>& steps = thought.plan.steps;
    if (steps.empty()) {
        return thought;
    }

    if (steps.front().what == Do::TAP && steps.front().key == Key::E) {
        const Plan stay{.steps = {steps.begin() + 1, steps.end()}, .words = thought.plan.words};
        const Rehearsed done = rehearse(from, stay, turn);
        ++thought.plans_tried;
        thought.frames += done.frames;
        if (!done.stopped && as_good(from.state, turn, done.after, thought.after)) {
            thought.plan = stay;
            thought.after = done.after;
            thought.checksum = done.checksum;
            return thought;
        }
    }

    steps.insert(steps.begin(), out.begin(), out.end());
    thought.plan.words = std::format("climb out; {}", thought.plan.words);
    return thought;
}

}  // namespace

Thought think(const Moment& from, Turn turn, const ThinkOptions& options) {
    // Rules are kept or broken by what the turn does, which every rehearsal
    // of it then writes down.
    const TurnRecord begun = options.rules.any() ? record_of(from.state, turn) : TurnRecord{};
    Moment recorded = from;
    recorded.record = options.rules.any() ? &begun : nullptr;
    Thought thought = seated_thought(recorded, turn, options);
    // Plays `plan` in the thought's plan's place, as its rehearsal `done`
    // left it.
    const auto play = [&thought](Plan plan, const Rehearsed& done) {
        thought.plan = std::move(plan);
        thought.after = done.after;
        thought.checksum = done.checksum;
    };
    if (options.paced && !thought.plan.steps.empty()) {
        // At a player's pace the turn is rehearsed once more; should the
        // pauses change how it ends (a mine went off, a worm slid), it is
        // played as quick as the hands go.
        Plan slow = paced(thought.plan);
        const Rehearsed done = rehearse(recorded, slow, turn);
        ++thought.plans_tried;
        thought.frames += done.frames;
        if (!done.stopped && done.after == thought.after && lawful(options.rules, done)) {
            play(std::move(slow), done);
        }
    }

    if (options.misses && !thought.plan.steps.empty()) {
        // The miss the turn plays with is none of those it was chosen by.
        // One that breaks a rule, as a worm that walks short of its crate
        // and fires, is no miss to play: another is drawn, and past
        // LAWFUL_MISSES the hands do not miss.
        std::uint32_t draw = luck_after(from.state.data.frame.frame, turn.team);
        for (std::int32_t tries = 0; tries < LAWFUL_MISSES; ++tries) {
            Plan off = missed(thought.plan, spread_of(options.taste.difficulty), draw);
            const Rehearsed done = rehearse(recorded, off, turn);
            ++thought.plans_tried;
            thought.frames += done.frames;
            if (lawful(options.rules, done)) {
                play(std::move(off), done);
                break;
            }

            draw = luck_after(draw, 1);
        }
    }

    return thought;
}

}  // namespace wh::bot
