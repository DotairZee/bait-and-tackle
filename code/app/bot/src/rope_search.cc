// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot's turns on the Ninja Rope, built a move at a time.
#include <wh/bot/rope_search.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/reach.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/bot/way_field.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

// The frames a worm let go of the rope may take to stand.
constexpr std::int32_t LANDING_MOST = 150;
// The degrees between one throw's aim and the next (rope_aims).
constexpr std::uint32_t AIM_BETWEEN = 8;
// A turn's time beyond this is a turn with no time limit: the scheme's
// "infinite" time starts the clock at more than 18 hours.
constexpr std::int32_t UNLIMITED_MS = 3'600'000;
// The frames kept back from a timed turn for letting go.
constexpr std::int32_t END_MARGIN = 20;
// How a rope turn part played is counted, before it is let go and judged:
// what the enemy lost as judge_turn() counts it, each pixel an enemy worm
// was knocked (up to KNOCK_MOST a worm), less how far the worm hangs from
// the nearest enemy, with how fast it swings toward it, and what its own
// team lost.
constexpr std::int64_t HIT_POINT = 10;
constexpr std::int64_t HIT_KILLED = 400;
constexpr std::int64_t KNOCK_POINT = 2;
constexpr std::int32_t KNOCK_MOST = 200;
constexpr std::int64_t NEAR_DIVISOR = 4;
constexpr std::int64_t DROWNED = 5000;
// The frames a part let go is watched in the air at most, and what a
// flight that knocks an enemy adds.
constexpr std::int32_t FLIGHT_MOST = 60;
constexpr std::int64_t FLIGHT_KNOCK = 400;
// An enemy this far from where it stood has been knocked.
constexpr std::int32_t KNOCKED_PIXELS = 4;
// The frames a flight is watched after the worm comes out of the air: the
// worm it lands on is knocked as it lands.
constexpr std::int32_t AFTER_LANDING = 10;
// A knock is watched this many frames to see how far it sends the enemy;
// one that sends it STRONG_KNOCK pixels or more is worth a turn.
constexpr std::int32_t KNOCK_WATCH = 30;
constexpr std::int32_t STRONG_KNOCK = 24;
constexpr std::int32_t FAR_AWAY = 100'000;
// The weapons fired from the rope, as players fire them: on the rope the
// fire key drops a mine, and launches a bazooka's or a grenade's shot along
// the way the worm swings, a 24th of its speed the power. A mine is tried
// with an enemy below it (MINE_ACROSS pixels either side, MINE_BELOW down),
// a grenade with one within GRENADE_REACH and not above, a bazooka with one
// within BAZOOKA_REACH along the way the worm swings, at BAZOOKA_SLOWEST
// 64ths of a pixel a frame or more: players' shots are mostly within these.
constexpr std::array ROPE_SHOTS{std::pair{Weapon::BAZOOKA, "bazooka"}, std::pair{Weapon::GRENADE, "grenade"},
                                std::pair{Weapon::MINE, "mine"}};
constexpr std::int32_t MINE_ACROSS = 40;
constexpr std::int32_t MINE_BELOW = 150;
constexpr std::int32_t GRENADE_REACH = 200;
constexpr std::int32_t GRENADE_ABOVE = 20;
constexpr std::int32_t BAZOOKA_REACH = 500;
constexpr std::int64_t BAZOOKA_SLOWEST = 64;
// The along-the-way test: the shot's way and the enemy's within an angle
// whose cosine is BAZOOKA_COSINE / BAZOOKA_COSINE_UNIT (about 40 degrees).
constexpr std::int64_t BAZOOKA_COSINE = 3;
constexpr std::int64_t BAZOOKA_COSINE_UNIT = 4;
// A shot is fired at once or SHOT_LATER frames on, the swing's keys held;
// at most SHOTS_EACH_MOVE shots are tried after each move.
constexpr std::array SHOT_LATER{0, 3, 6, 9};
constexpr std::size_t SHOTS_EACH_MOVE = 8;
// The frames the worm climbs its rope after dropping a mine or a grenade.
constexpr std::int32_t CLIMB_FRAMES = 60;
// A weapon's group key is pressed at most this many times.
constexpr std::int32_t MOST_GROUP_PRESSES = 6;
// Each pixel a frame the worm swings toward the nearest enemy counts
// SPEED_POINT: a worm swinging fast knocks the worms it hits.
constexpr std::int64_t SPEED_POINT = 20;
constexpr std::int64_t SPEED_FRACTION = 1024;
constexpr std::int64_t SPEED_UNIT = 64;
// Two rope turns kept after a move never leave the worm in the same square
// of this many pixels on a rope as long and as steep: the beam keeps ways
// that differ.
constexpr std::int32_t SQUARE = 12;
// Under rules that ask for a crate: what a part with it taken counts for
// above those still on their way; how far ahead along its swing a part is
// looked at, in frames, to see how fast it nears where it goes; how far one
// with no way there counts as; and the frames a worm let go of the rope
// flies before it throws it again, besides ROPE_FLIGHTS: a crate may lie at
// a long flight's end.
constexpr std::int64_t CRATE_TAKEN = 2000;
constexpr std::int32_t LOOK_AHEAD = 8;
constexpr std::int32_t NO_WAY_PIXELS = 4000;
constexpr std::int32_t LONG_FLIGHT = 20;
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
    bool landed = false;  // let go once already for the crate it has taken
};

// A weapon fired from the rope: how it leaves the worm, by the item of
// ROPE_SHOTS that leaves as it does, and its name in a plan's words.
struct RopeShot {
    Weapon weapon = Weapon::NONE;
    Weapon like = Weapon::NONE;
    std::string_view name;
};

// The weapons fired from the rope: those of ROPE_SHOTS, or under rules, for
// which `from` has a record, all of the match's that can be used there.
std::vector<RopeShot> shots_of(const Moment& from) {
    const sim::MatchState& state = from.state;
    std::vector<RopeShot> shots;
    shots.reserve(ROPE_SHOTS.size());
    for (const auto& [weapon, name] : ROPE_SHOTS) {
        shots.push_back({.weapon = weapon, .like = weapon, .name = name});
    }

    if (from.record == nullptr) {
        return shots;
    }

    for (std::size_t kind = 1; kind < sim::kind_count(state.setup); ++kind) {
        const Weapon weapon = sim::weapon_kind(kind);
        if (std::ranges::contains(shots, weapon, &RopeShot::weapon) || !is_attack(weapon) ||
            !usable_hanging(state, weapon)) {
            continue;
        }

        const Use use = use_of(state, weapon);
        if (use == Use::PLACED) {
            shots.push_back({.weapon = weapon, .like = Weapon::MINE, .name = "set down"});
        } else if (use == Use::CHARGED) {
            const bool thrown = sim::aimed_type(sim::weapon_def(state.setup, weapon)) == sim::AimedType::THROWN;
            shots.push_back({.weapon = weapon,
                             .like = thrown ? Weapon::GRENADE : Weapon::BAZOOKA,
                             .name = thrown ? "thrown bomb" : "launcher"});
        }
    }

    return shots;
}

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
        shots_ = shots_of(from);
        if (from.record == nullptr) {
            return;
        }

        fair_ = fair_targets(options.rules, *from.record, from.state);
        to_enemy_.emplace(from.state, fair_places(options.rules, *from.record, from.state));
        if (owes_crate(options.rules, *from.record)) {
            to_crate_.emplace(from.state, crates_asked_for(from.state, options.rules.crate));
        }
    }

    [[nodiscard]] bool spent() const {
        return left_ <= 0 || (options_.stop != nullptr && options_.stop->load()) ||
               (options_.enough && options_.enough());
    }

    RopeTurns run() {
        std::vector<Part> beam;
        std::vector<RopeAim> aims = rope_aims();
        // After a turn that got nowhere, the throws between those.
        const std::uint32_t aside =
            options_.taste.lull.turns > 0 ? luck_after(from_.state.data.frame.frame, turn_.team) % AIM_BETWEEN : 0;
        for (RopeAim& aim : aims) {
            aim.degrees -= static_cast<std::int32_t>(aside);
        }

        for (std::size_t index = options_.throws_from; index < aims.size(); index += options_.throws_of) {
            const RopeAim at = aims[index];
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

        const std::vector<Plan> moves = every_move();
        while (!beam.empty()) {
            beam = kept(std::move(beam), ROPE_FLOWN);
            for (Part& part : beam) {
                if (!spent()) {
                    fly(part);
                }
            }

            beam = kept(std::move(beam), ROPE_BEAM);
            std::size_t shots = 0;
            for (const Part& part : beam) {
                for (const RopeShot& shot : shots_) {
                    if (shots < SHOTS_EACH_MOVE && !spent() && worth_a_shot(part, shot)) {
                        ++shots;
                        shoot(part, shot);
                    }
                }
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
                            .value = 0,
                            .landed = part.landed};
                    if (play(on, move.steps)) {
                        on.steps.insert(on.steps.end(), move.steps.begin(), move.steps.end());
                        on.moves.push_back(move.words);
                        next.push_back(std::move(on));
                    }
                }
            }

            beam = std::move(next);
        }

        RopeTurns turns{.plans = {}, .tried = tried_, .frames = frames_, .taken = std::move(taken_)};
        for (auto& [value, plan] : best_) {
            turns.plans.push_back(std::move(plan));
        }

        return turns;
    }

private:
    // The moves tried from each part: rope_moves(), and with a crate to take
    // the long flights too.
    [[nodiscard]] std::vector<Plan> every_move() const {
        std::vector<Plan> moves = rope_moves();
        if (to_crate_) {
            for (const std::int32_t way : {ARROW_LEFT, ARROW_RIGHT}) {
                moves.push_back({.steps = {tap(Key::SPACE), keys(way, LONG_FLIGHT), tap(Key::SPACE),
                                           wait_for(WormState::NINJA_ROPE, ROPE_CATCH_MOST)},
                                 .words = std::format("rope again {} after {}", way == ARROW_LEFT ? "left" : "right",
                                                      LONG_FLIGHT)});
            }
        }

        return moves;
    }

    // The way to the crates while the worm of `copy` still has to take one,
    // else none.
    [[nodiscard]] const WayField* sought(const Rehearsal& copy) const {
        return to_crate_ && owes_crate(options_.rules, *copy.record()) ? &*to_crate_ : nullptr;
    }

    // Whether `team` is on another side than the turn's.
    [[nodiscard]] bool enemy(std::uint32_t team) const { return !same_side(from_.state, team, turn_.team); }

    // Whether a turn may be fought against `team`: any enemy, or those the
    // rules name.
    [[nodiscard]] bool fights(std::uint32_t team) const {
        return enemy(team) && (from_.record == nullptr || std::ranges::contains(fair_, team));
    }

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

        part.value = value_of(*part.copy);
        return true;
    }

    // `part`, its crate taken, let go: until the worm stands in its own
    // turn, a place to go on from; and played to its end, a turn that takes a
    // crate.
    void land(Part& part) {
        part.landed = true;
        end(part);
        Rehearsal copy(part.copy->moment());
        const std::vector<Step> let_go{tap(Key::SPACE)};
        Hands hands({.steps = let_go, .words = {}}, turn_);
        Hands rest({}, turn_);
        std::int32_t frames = 0;
        std::int32_t waited = 0;
        const auto on = [&] { return copy.playing() && playing_team(copy.state()) == turn_.team; };
        for (; on() && !hands.idle(); ++frames) {
            copy.frame(hands);
        }

        for (; on() && waited < LANDING_MOST && state_of(copy.state(), turn_.team, turn_.worm) != WormState::IDLE;
             ++waited) {
            copy.frame(rest);
        }

        frames_ += frames + waited;
        left_ -= frames + waited;
        const sim::Worm* const worm = worm_of(copy.state(), turn_.team, turn_.worm);
        if (!on() || worm == nullptr || state_of(copy.state(), turn_.team, turn_.worm) != WormState::IDLE ||
            taken_.size() >= ROPE_TAKEN) {
            return;
        }

        const Place at = place_of(*worm);
        if (std::ranges::any_of(taken_, [at](const Spot& spot) { return distance(spot.at, at) < SPOT_SQUARE; })) {
            return;
        }

        Spot spot{.at = at,
                  .steps = part.steps,
                  .words = words_of(part.moves) + ", let go",
                  .frames = part.frames + frames + waited,
                  .cost = 0,
                  .beside = false,
                  .copy = std::make_shared<const Rehearsal>(copy.moment())};
        spot.steps.push_back(let_go.front());
        // A wait of n frames lets the next step act on the frame after n + 1.
        if (waited > 0) {
            spot.steps.push_back(wait(waited - 1));
        }

        taken_.push_back(std::move(spot));
    }

    // `part` let go in a copy and watched until the worm is out of the air:
    // a worm flying into another knocks it. A flight that knocks an enemy
    // is let go and judged; how near the flight passes an enemy counts
    // toward the part.
    void fly(Part& part) {
        const WayField* const to_crate = sought(*part.copy);
        if (to_crate_ && to_crate == nullptr && !part.landed) {
            land(part);
        }

        const std::int32_t far = to_crate != nullptr ? way(*to_crate, part.copy->state()) : 0;
        std::int32_t least = far;
        Rehearsal copy(part.copy->moment());
        Hands hands({.steps = {tap(Key::SPACE)}, .words = {}}, turn_);
        const std::int32_t hanging = nearest_enemy(copy.state());
        std::int32_t closest = hanging;
        std::int32_t frames = 0;
        bool knocked = false;
        std::int32_t knocked_at = -1;
        std::int32_t landed = 0;
        for (; frames < FLIGHT_MOST && copy.playing() && (knocked || landed < AFTER_LANDING) &&
               (!knocked || frames < knocked_at + KNOCK_WATCH);
             ++frames) {
            copy.frame(hands);
            if (frames > KEY_GAP && state_of(copy.state(), turn_.team, turn_.worm) != WormState::KNOCKED) {
                ++landed;
            }

            closest = std::min(closest, nearest_enemy(copy.state()));
            least = to_crate != nullptr ? std::min(least, way(*to_crate, copy.state())) : least;
            if (to_crate != nullptr && sought(copy) == nullptr) {
                // The flight takes the crate.
                part.value += CRATE_TAKEN / 2;
                land(part);
                break;
            }

            if (!knocked && knocked_enemy(copy.state())) {
                knocked = true;
                knocked_at = frames;
            }
        }

        // How far the knock sends the enemy: a bump moves it a few pixels,
        // a fast worm's knock sends it flying.
        const std::int32_t sent = knocked ? farthest_knocked(copy.state()) : 0;

        frames_ += frames;
        left_ -= frames;
        part.value += (to_crate != nullptr ? far - least : hanging - closest) / NEAR_DIVISOR;
        if (sent >= STRONG_KNOCK) {
            part.value += FLIGHT_KNOCK + (KNOCK_POINT * std::min(sent, KNOCK_MOST));
            end(part);
        }
    }

    // How far the turn's worm is from where `field` leads, NO_WAY_PIXELS at
    // most.
    [[nodiscard]] std::int32_t way(const WayField& field, const sim::MatchState& state) const {
        const sim::Worm* const worm = worm_of(state, turn_.team, turn_.worm);
        return worm == nullptr ? NO_WAY_PIXELS : std::min(field.from(place_of(*worm)), NO_WAY_PIXELS);
    }

    // Whether `shot` fired from the rope where `part` leaves the worm could
    // reach an enemy (ROPE_SHOTS), and the rules let it.
    [[nodiscard]] bool worth_a_shot(const Part& part, const RopeShot& shot) const {
        const sim::MatchState& state = part.copy->state();
        const sim::Worm* const worm = worm_of(state, turn_.team, turn_.worm);
        const TurnRecord* const record = part.copy->record();
        if (worm == nullptr || !can_choose(state, turn_.team, shot.weapon) ||
            (record != nullptr && !may_attack(options_.rules, *record, state, shot.weapon, true))) {
            return false;
        }

        const Place at = place_of(*worm);
        const std::int64_t speed_x = worm->entity.block.speed_x.raw() / SPEED_FRACTION;
        const std::int64_t speed_y = worm->entity.block.speed_y.raw() / SPEED_FRACTION;
        const std::int64_t speed_squared = (speed_x * speed_x) + (speed_y * speed_y);
        return std::ranges::any_of(worms_, [&](const WormAt& other) {
            const sim::Worm* const now = worm_of(state, other.team, other.slot);
            if (!fights(other.team) || now == nullptr || health_of(state, other.team, other.slot) <= 0) {
                return false;
            }

            const Place there = place_of(*now);
            const std::int32_t across = there.x - at.x;
            const std::int32_t down = there.y - at.y;
            switch (shot.like) {
            case Weapon::MINE:
                return std::abs(across) <= MINE_ACROSS && down > 0 && down <= MINE_BELOW;
            case Weapon::GRENADE:
                return distance(at, there) <= GRENADE_REACH && down >= -GRENADE_ABOVE;
            default: {
                // cos(angle) >= 3/4, squared on both sides with the dot
                // product positive.
                const std::int64_t dot = (speed_x * across) + (speed_y * down);
                const std::int64_t away = distance(at, there);
                return speed_squared >= BAZOOKA_SLOWEST * BAZOOKA_SLOWEST && away <= BAZOOKA_REACH && dot > 0 &&
                       (BAZOOKA_COSINE_UNIT * BAZOOKA_COSINE_UNIT * dot * dot) >=
                           (BAZOOKA_COSINE * BAZOOKA_COSINE * speed_squared * away * away);
            }
            }
        });
    }

    // `shot`'s weapon chosen and fired from where `part` hangs, the swing's keys
    // held: its group key tapped until it is in hand, then the fire key at
    // once or a few frames on; the worm hangs still after, and the turn is
    // played to its end and judged.
    void shoot(const Part& part, const RopeShot& shot) {
        const Weapon weapon = shot.weapon;
        const std::int32_t arrows = !part.steps.empty() && part.steps.back().what == Do::KEYS ? part.steps.back().b : 0;
        const std::int32_t group = hotkey_group(from_.state, weapon);
        if (!grouped(weapon, group)) {
            return;
        }

        const Key group_key = GROUP_KEYS.at(static_cast<std::size_t>(group));
        Rehearsal chosen(part.copy->moment());
        std::vector<Step> choose;
        for (std::int32_t press = 0; press < MOST_GROUP_PRESSES && weapon_of(chosen.state(), turn_.team) != weapon;
             ++press) {
            const Step tap_key = keys(arrows, 2, group_key);
            Hands hands({.steps = {tap_key}, .words = {}}, turn_);
            for (std::int32_t frame = 0; frame < tap_key.a && chosen.playing(); ++frame) {
                chosen.frame(hands);
            }

            frames_ += tap_key.a;
            left_ -= tap_key.a;
            choose.push_back(tap_key);
        }

        if (weapon_of(chosen.state(), turn_.team) != weapon ||
            state_of(chosen.state(), turn_.team, turn_.worm) != WormState::NINJA_ROPE) {
            return;
        }

        for (const std::int32_t later : SHOT_LATER) {
            if (spent()) {
                return;
            }

            std::vector<Step> fire;
            if (later > 0) {
                fire.push_back(keys(arrows, later));
            }

            // A mine or a grenade goes off below: the worm climbs its rope
            // away from it, as players do.
            fire.insert(fire.end(), {keys(arrows, 2, Key::RETURN),
                                     keys(shot.like == Weapon::BAZOOKA ? 0 : ARROW_UP, CLIMB_FRAMES), keys(0, 1)});
            const Rehearsed done = rehearse(chosen.moment(), {.steps = fire, .words = {}}, turn_);
            ++tried_;
            frames_ += done.frames;
            left_ -= std::max<std::int64_t>(done.frames, 1);
            if (done.stopped || !lawful(options_.rules, done)) {
                continue;
            }

            Plan plan{.steps = part.steps, .words = words_of(part.moves)};
            plan.steps.insert(plan.steps.end(), choose.begin(), choose.end());
            plan.steps.insert(plan.steps.end(), fire.begin(), fire.end());
            plan.words += later > 0 ? std::format(", {} after {}", shot.name, later) : std::format(", {}", shot.name);
            keep(judge_turn(weapon, before_, done.rehearsal->state(), turn_, options_.taste), std::move(plan));
        }
    }

    // How far the turn's worm is from the nearest enemy.
    [[nodiscard]] std::int32_t nearest_enemy(const sim::MatchState& state) const {
        const sim::Worm* const worm = worm_of(state, turn_.team, turn_.worm);
        std::int32_t nearest = FAR_AWAY;
        for (const WormAt& other : worms_) {
            const sim::Worm* const now = worm_of(state, other.team, other.slot);
            if (worm != nullptr && fights(other.team) && now != nullptr &&
                health_of(state, other.team, other.slot) > 0) {
                nearest = std::min(nearest, distance(place_of(*worm), place_of(*now)));
            }
        }

        return nearest;
    }

    // The farthest an enemy worm is from where it stood as the turn
    // started.
    [[nodiscard]] std::int32_t farthest_knocked(const sim::MatchState& state) const {
        std::int32_t farthest = 0;
        for (const WormAt& other : worms_) {
            const sim::Worm* const now = worm_of(state, other.team, other.slot);
            if (enemy(other.team) && now != nullptr) {
                farthest = std::max(farthest, distance(other.at, place_of(*now)));
            }
        }

        return farthest;
    }

    // Whether an enemy worm has been knocked from where it stood as the
    // turn started.
    [[nodiscard]] bool knocked_enemy(const sim::MatchState& state) const {
        return std::ranges::any_of(worms_, [this, &state](const WormAt& other) {
            const sim::Worm* const now = worm_of(state, other.team, other.slot);
            const WormState flung = state_of(state, other.team, other.slot);
            return enemy(other.team) && now != nullptr &&
                   (distance(other.at, place_of(*now)) > KNOCKED_PIXELS || flung == WormState::FLYING ||
                    flung == WormState::SLIDING || flung == WormState::TUMBLING);
        });
    }

    // How a part played counts, before its end.
    [[nodiscard]] std::int64_t value_of(const Rehearsal& copy) const {
        const sim::MatchState& state = copy.state();
        std::int64_t value = 0;
        const std::vector<std::int32_t> health = healths(state);
        const std::vector<std::int32_t> alive = alive_worms(state);
        for (std::size_t index = 0; index < health.size() && index < health_.size(); ++index) {
            const std::int64_t lost = health_[index] - health[index];
            const std::int64_t killed = alive_.at(index) - alive.at(index);
            value += enemy(static_cast<std::uint32_t>(index + 1)) ? (HIT_POINT * lost) + (HIT_KILLED * killed)
                                                                  : -(OWN_POINT * lost) - (OWN_KILLED * killed);
        }

        const sim::Worm* const worm = worm_of(state, turn_.team, turn_.worm);
        if (worm == nullptr) {
            return value - DROWNED;
        }

        const Place at = place_of(*worm);
        // Under rules the way goes round the land: to a crate, and with it
        // taken to a worm they let the turn hurt.
        if (to_enemy_) {
            const WayField* const to_crate = sought(copy);
            const WayField& field = to_crate != nullptr ? *to_crate : *to_enemy_;
            const std::int32_t far = way(field, state);
            const Place ahead{.x = at.x + static_cast<std::int32_t>(std::int64_t{worm->entity.block.speed_x.raw()} *
                                                                    LOOK_AHEAD / math::Fixed::ONE_RAW),
                              .y = at.y + static_cast<std::int32_t>(std::int64_t{worm->entity.block.speed_y.raw()} *
                                                                    LOOK_AHEAD / math::Fixed::ONE_RAW)};
            const std::int32_t gained = far - std::min(field.from(ahead), NO_WAY_PIXELS);
            return value + (to_crate_ && to_crate == nullptr ? CRATE_TAKEN : 0) +
                   (SPEED_POINT * std::clamp(gained, -LOOK_AHEAD * LOOK_AHEAD, LOOK_AHEAD * LOOK_AHEAD) / LOOK_AHEAD) -
                   (far / NEAR_DIVISOR);
        }

        std::int32_t nearest_away = 0;
        Place nearest_at = at;
        for (const WormAt& other : worms_) {
            if (!enemy(other.team)) {
                continue;
            }

            const sim::Worm* const now = worm_of(state, other.team, other.slot);
            if (now == nullptr || health_of(state, other.team, other.slot) <= 0) {
                continue;
            }

            const Place there = place_of(*now);
            value += KNOCK_POINT * std::min(distance(other.at, there), KNOCK_MOST);
            const std::int32_t away = distance(at, there);
            if (nearest_away == 0 || away < nearest_away) {
                nearest_away = away;
                nearest_at = there;
            }
        }

        // How fast the worm swings at the nearest enemy: speeds are 16.16
        // pixels a frame, counted here in 64ths of a pixel.
        if (nearest_away > 0) {
            const std::int64_t towards = ((std::int64_t{worm->entity.block.speed_x.raw()} * (nearest_at.x - at.x)) +
                                          (std::int64_t{worm->entity.block.speed_y.raw()} * (nearest_at.y - at.y))) /
                                         (std::int64_t{nearest_away} * SPEED_FRACTION);
            value += (SPEED_POINT * towards) / SPEED_UNIT;
        }

        return value - (nearest_away / NEAR_DIVISOR);
    }

    // The best `count` parts, no two leaving the worm in the same square.
    [[nodiscard]] std::vector<Part> kept(std::vector<Part>&& parts, std::size_t count) const {
        std::vector<Part> all = std::move(parts);
        std::ranges::stable_sort(all, [](const Part& one, const Part& other) { return one.value > other.value; });
        std::vector<Part> best;
        std::set<std::array<std::int32_t, 4>> squares;
        for (Part& part : all) {
            if (best.size() >= count) {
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
        if (done.stopped || !lawful(options_.rules, done)) {
            return;
        }

        Plan plan{.steps = part.steps, .words = words_of(part.moves)};
        plan.steps.insert(plan.steps.end(), ending.steps.begin(), ending.steps.end());
        plan.words += ending.steps.size() > 1 ? ", let go, then skip" : ", let go";
        keep(judge_turn(Weapon::NINJA_ROPE, before_, done.rehearsal->state(), turn_, options_.taste), std::move(plan));
    }

    // `plan`, judged `value`, among the best turns if it is one of them.
    void keep(std::int64_t value, Plan&& plan) {
        best_.emplace_back(value, std::move(plan));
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
    std::vector<RopeShot> shots_;
    // Under rules: the teams they let the turn hurt, the way to those, the
    // way to the crates they ask for while the turn owes one, and the places
    // stood at with one taken.
    std::vector<std::uint32_t> fair_;
    std::optional<WayField> to_enemy_;
    std::optional<WayField> to_crate_;
    std::vector<Spot> taken_;
};

}  // namespace

std::vector<Plan> rope_moves() {
    std::vector<Plan> moves;
    for (const std::int32_t way : {ARROW_LEFT, ARROW_RIGHT}) {
        const std::string_view name = way == ARROW_LEFT ? "left" : "right";
        moves.push_back({.steps = {keys(way, ROPE_MOVE_FRAMES)}, .words = std::format("swing {}", name)});
        for (const std::int32_t wind : {ARROW_UP, ARROW_DOWN}) {
            moves.push_back(
                {.steps = {keys(way | wind, ROPE_MOVE_FRAMES)},
                 .words = std::format("swing {} {}", name, wind == ARROW_UP ? "winding in" : "letting out")});
        }
    }

    moves.push_back({.steps = {keys(ARROW_UP, ROPE_MOVE_FRAMES)}, .words = "wind in"});
    moves.push_back({.steps = {keys(ARROW_DOWN, ROPE_MOVE_FRAMES)}, .words = "let out"});
    moves.push_back({.steps = {keys(0, ROPE_MOVE_FRAMES)}, .words = "hang"});
    // In the air the fire and jump keys swap too: the Space bar throws the
    // rope again, along the aim, the way the worm faces.
    for (const std::int32_t flight : ROPE_FLIGHTS) {
        for (const std::int32_t way : {ARROW_LEFT, ARROW_RIGHT}) {
            moves.push_back(
                {.steps = {tap(Key::SPACE), keys(way, flight), tap(Key::SPACE),
                           wait_for(WormState::NINJA_ROPE, ROPE_CATCH_MOST)},
                 .words = std::format("rope again {} after {}", way == ARROW_LEFT ? "left" : "right", flight)});
        }
    }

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
    // A rope turn pays by what it fires: without a weapon fired from the
    // rope, none is tried. A crate the rules ask for is worth one too, and
    // may give the weapon.
    if (!can_choose(from.state, turn.team, Weapon::NINJA_ROPE)) {
        return {};
    }

    if (from.record != nullptr && owes_crate(options.rules, *from.record)) {
        return crates_asked_for(from.state, options.rules.crate).empty() ? RopeTurns{}
                                                                         : RopeSearch(from, turn, options).run();
    }

    const std::vector<RopeShot> shots = shots_of(from);
    return std::ranges::any_of(
               shots, [&from, turn](const RopeShot& shot) { return can_choose(from.state, turn.team, shot.weapon); })
               ? RopeSearch(from, turn, options).run()
               : RopeTurns{};
}

}  // namespace wh::bot
