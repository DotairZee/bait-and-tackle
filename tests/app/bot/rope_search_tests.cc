// SPDX-License-Identifier: GPL-3.0-or-later
// The rope's turns: their moves, how they end, and the search that builds
// them a move at a time, in the test match with a ledge put above the worm
// for the rope to catch on.
#include <bot_match.hh>
#include <crate_drop.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/choice.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/rope_search.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace wh::bot {

namespace {

constexpr std::int32_t BITS_A_BYTE = 8;
// The ledge: this far above the worm, this wide either side of it and this
// thick.
constexpr std::int32_t LEDGE_ABOVE = 120;
constexpr std::int32_t LEDGE_HALF_WIDTH = 220;
constexpr std::int32_t LEDGE_THICKNESS = 6;
// A thought's budget in the tests: enough for the rope's share to build a
// few moves.
constexpr std::int64_t TEST_BUDGET = 150'000;

void set_land(sim::MatchState& state, Place place) {
    sim::CollisionMask& mask = state.landscape.mask;
    const std::size_t at =
        (static_cast<std::size_t>(place.y) * mask.stride) + static_cast<std::size_t>(place.x / BITS_A_BYTE);
    mask.rows.at(at) = static_cast<std::uint8_t>(mask.rows.at(at) | (1U << (place.x % BITS_A_BYTE)));
}

// The test match as it stands, with a ledge above the turn's worm.
struct LedgeMatch {
    LedgeMatch() : state(std::make_unique<sim::MatchState>(match.live->state())) {
        const sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
        REQUIRE(worm != nullptr);
        const Place at = place_of(*worm);
        for (std::int32_t y = at.y - LEDGE_ABOVE - LEDGE_THICKNESS; y < at.y - LEDGE_ABOVE; ++y) {
            for (std::int32_t x = at.x - LEDGE_HALF_WIDTH; x <= at.x + LEDGE_HALF_WIDTH; ++x) {
                if (x >= 0 && y >= 0 && x < state->landscape.mask.width && y < state->landscape.mask.height) {
                    set_land(*state, {.x = x, .y = y});
                }
            }
        }
    }

    [[nodiscard]] Moment moment() const {
        const Moment live = match.moment();
        return {.state = *state,
                .input = live.input,
                .devices = live.devices,
                .now_ms = live.now_ms,
                .timing = live.timing,
                .online = live.online};
    }

    testing::BotMatch match;
    std::unique_ptr<sim::MatchState> state;
};

}  // namespace

TEST_CASE("the rope's moves: short swings with no gap between them, and the rope thrown again in the air", "[rope]") {
    const std::vector<Plan> moves = rope_moves();
    CHECK(moves.size() == 9 + (2 * ROPE_FLIGHTS.size()));
    std::set<std::string> names;
    std::size_t swings = 0;
    for (const Plan& move : moves) {
        names.insert(move.words);
        if (move.steps.size() == 1) {
            ++swings;
            CHECK(move.steps.front().what == Do::KEYS);
            CHECK(move.steps.front().a == ROPE_MOVE_FRAMES);
            continue;
        }

        // Let go, fly, throw again, catch.
        REQUIRE(move.steps.size() == 4);
        CHECK(move.steps[0].what == Do::TAP);
        CHECK(move.steps[0].key == Key::SPACE);
        CHECK(move.steps[1].what == Do::KEYS);
        CHECK(move.steps[2].key == Key::SPACE);
        CHECK(move.steps[3].what == Do::WAIT_STATE);
        CHECK(move.steps[3].a == static_cast<std::int32_t>(WormState::NINJA_ROPE));
    }

    CHECK(swings == 9);
    CHECK(names.size() == moves.size());
}

TEST_CASE("a rope turn ends with the Space bar on the rope, then the turn skipped once the worm stands", "[rope]") {
    const LedgeMatch ledge;
    const Moment from = ledge.moment();
    // Standing, there is no rope to let go of: the turn is skipped at once.
    const RopeEnd standing = rope_end(from, ledge.match.turn);
    CHECK(standing.ends_turn);
    REQUIRE_FALSE(standing.steps.empty());
    CHECK(standing.steps.front().what == Do::WAIT);
    CHECK(std::ranges::any_of(
        standing.steps, [](const Step& step) { return step.what == Do::SELECT && step.weapon == Weapon::SKIP_GO; }));

    // Hanging on a rope caught on the ledge.
    const std::vector<RopeAim> catches = rope_catches(from, ledge.match.turn);
    REQUIRE_FALSE(catches.empty());
    Rehearsal hanging(from);
    Hands hands({.steps = rope_throw(catches.front()), .words = {}}, ledge.match.turn);
    for (std::int32_t frame = 0; frame < MOST_REHEARSAL_FRAMES && !hands.idle(); ++frame) {
        hanging.frame(hands);
    }

    REQUIRE(state_of(hanging.state(), ledge.match.turn.team, ledge.match.turn.worm) == WormState::NINJA_ROPE);
    const RopeEnd hung = rope_end(hanging.moment(), ledge.match.turn);
    CHECK(hung.frames > 0);
    REQUIRE_FALSE(hung.steps.empty());
    CHECK(hung.steps.front().what == Do::TAP);
    CHECK(hung.steps.front().key == Key::SPACE);

    // The Space bar lets go: the worm leaves the rope.
    Rehearsal let_go(hanging.moment());
    Hands letting({.steps = {hung.steps.front()}, .words = {}}, ledge.match.turn);
    for (std::int32_t frame = 0; frame < ROPE_MOVE_FRAMES; ++frame) {
        let_go.frame(letting);
    }

    CHECK(state_of(let_go.state(), ledge.match.turn.team, ledge.match.turn.worm) != WormState::NINJA_ROPE);

    // Played on, the end leaves the worm off the rope and the turn over.
    if (hung.ends_turn) {
        const Rehearsed done = rehearse(hanging.moment(), {.steps = hung.steps, .words = {}}, ledge.match.turn);
        CHECK_FALSE(done.stopped);
    }
}

TEST_CASE("the rope's search builds turns that play as their parts did, within its budget", "[rope]") {
    const LedgeMatch ledge;
    const Moment from = ledge.moment();
    const std::int64_t budget = TEST_BUDGET / ROPE_SHARE;
    const RopeTurns turns = rope_turns(from, ledge.match.turn, {.most_frames = budget});
    REQUIRE_FALSE(turns.plans.empty());
    CHECK(turns.plans.size() <= ROPE_BEST);
    CHECK(turns.tried > rope_moves().size());
    CHECK(turns.frames >= budget);
    CHECK(turns.frames < budget + (std::int64_t{2} * MOST_REHEARSAL_FRAMES));

    for (const Plan& plan : turns.plans) {
        CHECK(plan.words.starts_with("rope "));
        // Played from the turn's start in one go, every step is done and
        // the worm is off the rope. (A worm that lands hard in the test
        // match lies there past the rehearsal's last frame, so the next
        // turn is not awaited here.)
        const Rehearsed done = rehearse(from, plan, ledge.match.turn);
        CHECK_FALSE(done.stopped);
        CHECK(state_of(done.rehearsal->state(), ledge.match.turn.team, ledge.match.turn.worm) != WormState::NINJA_ROPE);
    }

    // The same search again finds the same turns.
    const RopeTurns again = rope_turns(from, ledge.match.turn, {.most_frames = budget});
    REQUIRE(again.plans.size() == turns.plans.size());
    CHECK(again.plans.front().words == turns.plans.front().words);
}

TEST_CASE("the rope's search stops when told, and finds nothing for a team with no rope left", "[rope]") {
    const LedgeMatch ledge;
    const std::atomic<bool> stop{true};
    const RopeTurns stopped = rope_turns(ledge.moment(), ledge.match.turn, {.most_frames = TEST_BUDGET, .stop = &stop});
    CHECK(stopped.plans.empty());
    CHECK(stopped.tried == 0);

    // A team with no rope left has no rope turns.
    const auto ropeless = std::make_unique<sim::MatchState>(ledge.match.live->state());
    for (sim::AllianceInventory& inventory : ropeless->data.teams.inventories) {
        inventory.counts[ids::weapon_index(Weapon::NINJA_ROPE)] = 0;
    }

    const Moment live = ledge.match.moment();
    const Moment without{.state = *ropeless, .input = live.input, .devices = live.devices, .now_ms = live.now_ms};
    REQUIRE_FALSE(can_choose(*ropeless, ledge.match.turn.team, Weapon::NINJA_ROPE));
    const RopeTurns none = rope_turns(without, ledge.match.turn, {.most_frames = TEST_BUDGET});
    CHECK(none.plans.empty());
    CHECK(none.tried == 0);
}

TEST_CASE("the rope's search ends once it has had its time", "[rope]") {
    const LedgeMatch ledge;
    const RopeTurns none =
        rope_turns(ledge.moment(), ledge.match.turn, {.most_frames = TEST_BUDGET, .enough = [] { return true; }});
    CHECK(none.plans.empty());
    CHECK(none.frames == 0);
}

TEST_CASE("the rope's search fires from the rope at an enemy within reach, choosing the weapon mid-swing", "[rope]") {
    // In the test match an enemy stands 81 pixels from the turn's worm,
    // within a grenade's reach of the rope.
    const LedgeMatch ledge;
    const Moment from = ledge.moment();
    const RopeTurns turns = rope_turns(from, ledge.match.turn, {.most_frames = TEST_BUDGET / ROPE_SHARE});
    REQUIRE_FALSE(turns.plans.empty());
    const Plan& plan = turns.plans.front();
    // Its words end with the weapon fired, and how many frames on.
    const std::string last = plan.words.substr(plan.words.rfind(", ") + 2);
    CHECK((last.starts_with("bazooka") || last.starts_with("grenade") || last.starts_with("mine")));

    // The weapon's group key, then the fire key, each tapped in a KEYS
    // step: the swing's arrows stay down through both.
    const auto tapped = [&plan](Key key) {
        return std::ranges::find_if(plan.steps,
                                    [key](const Step& step) { return step.what == Do::KEYS && step.key == key; });
    };
    const auto fired = tapped(Key::RETURN);
    REQUIRE(fired != plan.steps.end());
    CHECK(std::ranges::any_of(plan.steps.begin(), fired, [](const Step& step) {
        return step.what == Do::KEYS && std::ranges::find(GROUP_KEYS, step.key) != GROUP_KEYS.end();
    }));

    // Played from the turn's start, the shot costs the enemy health.
    const Rehearsed done = rehearse(from, plan, ledge.match.turn);
    REQUIRE_FALSE(done.stopped);
    const std::vector<std::int32_t> before = healths(*ledge.state);
    const std::vector<std::int32_t> after = healths(done.rehearsal->state());
    const std::size_t enemy = ledge.match.turn.team == 1 ? 1 : 0;
    CHECK(after.at(enemy) < before.at(enemy));
}

TEST_CASE("the rope's search finds nothing for a team with no weapon to fire from the rope", "[rope]") {
    const LedgeMatch ledge;
    auto unarmed = std::make_unique<sim::MatchState>(*ledge.state);
    for (sim::AllianceInventory& inventory : unarmed->data.teams.inventories) {
        for (const Weapon weapon : {Weapon::BAZOOKA, Weapon::GRENADE, Weapon::MINE}) {
            inventory.counts[ids::weapon_index(weapon)] = 0;
        }
    }

    const Moment live = ledge.moment();
    const Moment without{.state = *unarmed, .input = live.input, .devices = live.devices, .now_ms = live.now_ms};
    REQUIRE(can_choose(*unarmed, ledge.match.turn.team, Weapon::NINJA_ROPE));
    const RopeTurns none = rope_turns(without, ledge.match.turn, {.most_frames = TEST_BUDGET});
    CHECK(none.plans.empty());
    CHECK(none.tried == 0);
}

TEST_CASE(
    "a thought with the rope weighs the rope's turns with its other plans, the rope's frames on top of its "
    "budget",
    "[rope]") {
    const LedgeMatch ledge;
    const Moment from = ledge.moment();
    const RopeTurns ropes = rope_turns(from, ledge.match.turn, {.most_frames = TEST_BUDGET / ROPE_SHARE});
    REQUIRE(ropes.frames > 0);
    const Thought thought = think(from, ledge.match.turn, {.most_frames = TEST_BUDGET, .rope = true});
    REQUIRE_FALSE(thought.plan.steps.empty());
    // The rest of the search spends its whole budget, none of it taken by
    // the rope's turns. Six searches share the rope's frames out: each may
    // end a rehearsal late, and its best turns are judged after.
    constexpr std::int64_t SEARCHES = 6;
    constexpr std::int64_t PAST_BUDGET = 4 + (SEARCHES * (1 + static_cast<std::int64_t>(ROPE_BEST)));
    CHECK(thought.frames >= TEST_BUDGET + (TEST_BUDGET / ROPE_SHARE));
    CHECK(thought.frames < TEST_BUDGET + ropes.frames + (PAST_BUDGET * MOST_REHEARSAL_FRAMES) + ROUND_END_FRAMES);
    const Rehearsed again = rehearse(from, thought.plan, ledge.match.turn);
    CHECK(again.checksum == thought.checksum);
    CHECK(again.after == thought.after);
}

TEST_CASE("asked for a crate first, the rope's search takes one before it fires, and gives the places it stands at",
          "[rope]") {
    const LedgeMatch ledge;
    const Turn turn = ledge.match.turn;
    const RuleSet roper = rules_of(SchemeRules::ROPER);
    const Moment live = ledge.moment();
    const auto from_of = [&live](const sim::MatchState& state, const TurnRecord& record) {
        return Moment{.state = state,
                      .input = live.input,
                      .devices = live.devices,
                      .now_ms = live.now_ms,
                      .timing = live.timing,
                      .online = live.online,
                      .record = &record};
    };

    // With none on the map there is nothing to rope for.
    const TurnRecord without = record_of(*ledge.state, turn);
    CHECK(rope_turns(from_of(*ledge.state, without), turn, {.most_frames = TEST_BUDGET, .rules = roper}).tried == 0);

    const auto state = std::make_unique<sim::MatchState>(*ledge.state);
    const sim::Worm* const worm = worm_of(*state, turn.team, turn.worm);
    REQUIRE(worm != nullptr);
    constexpr std::int32_t SWING_AWAY = 60;
    const Place stands = place_of(*worm);
    testing::drop_crate(*state, {.x = stands.x - SWING_AWAY, .y = stands.y}, sim::CrateKind::HEALTH);
    const TurnRecord begun = record_of(*state, turn);
    const Moment from = from_of(*state, begun);
    const RopeTurns turns = rope_turns(from, turn, {.most_frames = TEST_BUDGET, .rules = roper});
    REQUIRE_FALSE(turns.plans.empty());
    for (const Plan& plan : turns.plans) {
        INFO(plan.words);
        const Rehearsed done = rehearse(from, plan, turn);
        CHECK_FALSE(done.stopped);
        CHECK(lawful(roper, done));
    }

    CHECK(std::ranges::any_of(turns.plans, [&](const Plan& plan) {
        const Rehearsed done = rehearse(from, plan, turn);
        return !owes_crate(roper, *done.rehearsal->record());
    }));
    CHECK(turns.taken.size() <= ROPE_TAKEN);
    for (const Spot& spot : turns.taken) {
        INFO(spot.words);
        CHECK_FALSE(owes_crate(roper, *spot.copy->record()));
        CHECK(playing_team(spot.copy->state()) == turn.team);
    }
}

TEST_CASE("a few searches share out the rope's throws", "[rope]") {
    const LedgeMatch ledge;
    const Moment from = ledge.moment();
    constexpr std::size_t SHARES = 3;
    std::set<std::string> first;
    for (std::size_t share = 0; share < SHARES; ++share) {
        const RopeTurns turns =
            rope_turns(from, ledge.match.turn,
                       {.most_frames = TEST_BUDGET / ROPE_SHARE, .throws_from = share, .throws_of = SHARES});
        for (const Plan& plan : turns.plans) {
            first.insert(plan.words.substr(0, plan.words.find(',')));
        }
    }

    CHECK(first.size() > 1);
}

}  // namespace wh::bot
