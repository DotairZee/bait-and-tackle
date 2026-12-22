// SPDX-License-Identifier: GPL-3.0-or-later
// When a Bait & Tackle match's sudden death starts, and how often its water
// rises (manager/sudden_death_pace.hh).
#include <manager/manager_construct.hh>
#include <manager/manager_update.hh>
#include <manager/sudden_death_pace.hh>
#include <manager/turn.hh>

#include <support/synthetic_match.hh>
#include <support/test_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <initializer_list>
#include <type_traits>
#include <vector>

using namespace wh::sim;
using wh::sim::testing::TestMatch;

namespace {

constexpr std::uint32_t QUARTER_HOUR = 15 * 60 * 1000;

TestMatch paced_match(const SuddenDeathRule& rule, std::initializer_list<int> worms) {
    TestMatch match(worms);
    match.state.setup.bt.on = true;
    match.state.setup.bt.sudden_death = rule;
    return match;
}

std::uint32_t round_time(SuddenDeathStart start, std::initializer_list<int> worms) {
    TestMatch match = paced_match({.start = start}, worms);
    return start_sudden_death_pace(match.state, QUARTER_HOUR);
}

// A match past its round time, its turns counted from none.
TestMatch out_of_round_time(const SuddenDeathRule& rule, std::initializer_list<int> worms) {
    TestMatch match = paced_match(rule, worms);
    match.manager().turn.round_time_left_ms = start_sudden_death_pace(match.state, 0);
    return match;
}

// Turns started until sudden death is due, up to `most`.
int turns_until_due(TestMatch& match, int most = 1000) {
    const ManagerTurnBlock& turn = match.manager().turn;
    for (int turns = 0; turns < most; ++turns) {
        if (sudden_death_due(match.state, turn)) {
            return turns;
        }

        CHECK(count_sudden_death_turn(match.state, turn));
    }

    return most;
}

void kill(TestMatch& match, std::uint32_t team, std::uint32_t worm) { match.record(team, worm).health = 0; }

// The manager's update between two turns, which starts the next.
void update(TestMatch& match) {
    match.call(match.root, [](auto& object, MatchDelivery& delivery) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Manager>) {
            update_turn(object, delivery);
        }
    });
}

}  // namespace

TEST_CASE("WA's sudden death counts nothing and keeps the scheme's round time", "[manager][sudden death]") {
    TestMatch match = paced_match({}, {8, 8, 8});
    CHECK(start_sudden_death_pace(match.state, QUARTER_HOUR) == QUARTER_HOUR);
    CHECK(count_sudden_death_turn(match.state, match.manager().turn));
    CHECK(match.state.bt.sudden_death == SuddenDeathCount{});
    CHECK_FALSE(sudden_death_waits_for_turns(match.state));
    CHECK_FALSE(sudden_death_due(match.state, match.manager().turn));
}

TEST_CASE("the round time grows with the worms, in proportion or by the square root, and never shrinks",
          "[manager][sudden death]") {
    CHECK(round_time(SuddenDeathStart::WORM_TIME, {4, 4}) == QUARTER_HOUR);
    CHECK(round_time(SuddenDeathStart::WORM_TIME, {1, 1}) == QUARTER_HOUR);
    CHECK(round_time(SuddenDeathStart::WORM_TIME, {8, 8}) == 2 * QUARTER_HOUR);
    CHECK(round_time(SuddenDeathStart::WORM_TIME, {8, 8, 8, 8, 8, 8}) == 6 * QUARTER_HOUR);

    CHECK(round_time(SuddenDeathStart::SOFT_TIME, {1, 1}) == QUARTER_HOUR);
    CHECK(round_time(SuddenDeathStart::SOFT_TIME, {8, 8, 8, 8}) == 2 * QUARTER_HOUR);
    // Eighty worms of ten teams.
    CHECK(round_time(SuddenDeathStart::WORM_TIME, {8, 8, 8, 8, 8, 8, 8, 8, 8, 8}) == 10 * QUARTER_HOUR);
    // The square root of 6, to the millisecond below.
    CHECK(round_time(SuddenDeathStart::SOFT_TIME, {8, 8, 8, 8, 8, 8}) == 2'204'540);

    // The others keep the scheme's as their least.
    for (const SuddenDeathStart start :
         {SuddenDeathStart::WORM_TURNS, SuddenDeathStart::TEAM_TURNS, SuddenDeathStart::STALEMATE}) {
        CHECK(round_time(start, {8, 8, 8, 8}) == QUARTER_HOUR);
    }

    // The longest a clock can hold, for a scheme's longest and many worms.
    TestMatch match = paced_match({.start = SuddenDeathStart::WORM_TIME}, {8, 8, 8, 8, 8, 8});
    CHECK(start_sudden_death_pace(match.state, 2'000'000'000) == 2'147'483'647);
}

TEST_CASE("sudden death by turns is due once enough were played for each worm or team that started",
          "[manager][sudden death]") {
    TestMatch by_worm = out_of_round_time({.start = SuddenDeathStart::WORM_TURNS, .turns = 3}, {3, 2});
    CHECK(turns_until_due(by_worm) == 15);

    TestMatch by_team = out_of_round_time({.start = SuddenDeathStart::TEAM_TURNS, .turns = 10}, {3, 2, 2});
    // The dead still count, as they started.
    kill(by_team, 3, 1);
    kill(by_team, 3, 2);
    CHECK(turns_until_due(by_team) == 30);

    // Not before the round time is over, nor once it began or was drawn.
    ManagerTurnBlock& turn = by_team.manager().turn;
    turn.round_time_left_ms = 1;
    CHECK_FALSE(sudden_death_due(by_team.state, turn));
    turn.round_time_left_ms = 0;
    turn.sudden_death_turns = 1;
    CHECK_FALSE(sudden_death_due(by_team.state, turn));
    turn.sudden_death_turns = 0;
    turn.sudden_death = 1;
    CHECK_FALSE(sudden_death_due(by_team.state, turn));
    turn.sudden_death = 0;
    CHECK(sudden_death_due(by_team.state, turn));

    // A turn that places a worm is no turn played.
    TestMatch placing = out_of_round_time({.start = SuddenDeathStart::TEAM_TURNS, .turns = 1}, {1, 1});
    placing.manager().turn.cursors.placing_worms = 1;
    CHECK(turns_until_due(placing, 20) == 20);
    placing.manager().turn.cursors.placing_worms = 0;
    CHECK(turns_until_due(placing) == 2);
}

TEST_CASE("a stalemate is so many turns of every team left with no worm dying", "[manager][sudden death]") {
    TestMatch match = out_of_round_time({.start = SuddenDeathStart::STALEMATE, .turns = 2}, {2, 2, 1});
    const ManagerTurnBlock& turn = match.manager().turn;
    for (int turns = 0; turns < 5; ++turns) {
        CHECK(count_sudden_death_turn(match.state, turn));
        CHECK_FALSE(sudden_death_due(match.state, turn));
    }

    // A worm dies in the sixth: the count starts again, for the two teams left.
    CHECK(count_sudden_death_turn(match.state, turn));
    kill(match, 3, 1);
    CHECK_FALSE(sudden_death_due(match.state, turn));
    CHECK(turns_until_due(match) == 4);

    // The tenth team counts until its last worm dies.
    TestMatch wide =
        out_of_round_time({.start = SuddenDeathStart::STALEMATE, .turns = 2}, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1});
    CHECK(count_sudden_death_turn(wide.state, wide.manager().turn));
    kill(wide, 10, 1);
    CHECK_FALSE(sudden_death_due(wide.state, wide.manager().turn));
    CHECK(turns_until_due(wide) == 18);
}

TEST_CASE("a scheme whose round ends with its time ends once the turns were played too", "[manager][sudden death]") {
    TestMatch match = out_of_round_time({.start = SuddenDeathStart::TEAM_TURNS, .turns = 2}, {1, 1});
    match.state.settings.win_condition = WinCondition::LAST_ALLIANCE;
    match.state.settings.no_team_draw_after_delay = true;
    const Manager& manager = match.manager();
    for (int turns = 0; turns < 4; ++turns) {
        CHECK_FALSE(round_over(manager, match.state));
        CHECK(count_sudden_death_turn(match.state, manager.turn));
    }

    CHECK(round_over(manager, match.state));
    // There is no sudden death to start.
    CHECK_FALSE(sudden_death_due(match.state, manager.turn));
}

TEST_CASE("the lines warn of sudden death in the last round of turns before it", "[manager][sudden death]") {
    TestMatch match = out_of_round_time({.start = SuddenDeathStart::TEAM_TURNS, .turns = 3}, {1, 1});
    const ManagerTurnBlock& turn = match.manager().turn;
    std::vector<bool> near;
    near.reserve(6);
    for (int turns = 0; turns < 6; ++turns) {
        near.push_back(sudden_death_near(match.state, turn));
        CHECK(count_sudden_death_turn(match.state, turn));
    }

    CHECK(near == std::vector{false, false, false, false, true, true});

    // As WA has it, by the clock alone.
    TestMatch wa = paced_match({}, {1, 1});
    wa.manager().turn.round_time_left_ms = 180'000;
    CHECK_FALSE(sudden_death_near(wa.state, wa.manager().turn));
    wa.manager().turn.round_time_left_ms = 179'999;
    CHECK(sudden_death_near(wa.state, wa.manager().turn));
    wa.manager().turn.round_time_left_ms = 0;
    CHECK_FALSE(sudden_death_near(wa.state, wa.manager().turn));
}

TEST_CASE("the water rises once in a round of the teams still playing, where the rule says so",
          "[manager][sudden death]") {
    TestMatch match = paced_match({.water_by_round = true}, {1, 1, 1});
    ManagerTurnBlock& turn = match.manager().turn;
    static_cast<void>(start_sudden_death_pace(match.state, 0));
    // Before sudden death none is counted.
    CHECK_FALSE(count_sudden_death_turn(match.state, turn));
    turn.sudden_death = 1;
    std::vector<bool> rises;
    rises.reserve(6);
    for (int turns = 0; turns < 6; ++turns) {
        rises.push_back(count_sudden_death_turn(match.state, turn));
    }

    CHECK(rises == std::vector{false, false, true, false, false, true});

    // With a team gone, every two turns.
    kill(match, 3, 1);
    CHECK_FALSE(count_sudden_death_turn(match.state, turn));
    CHECK(count_sudden_death_turn(match.state, turn));
}

TEST_CASE("the round's time running out draws no turns where the rule counts them, and its end starts sudden death",
          "[manager][sudden death]") {
    TestMatch match = paced_match({.start = SuddenDeathStart::TEAM_TURNS, .turns = 1}, {1, 1});
    match.state.settings.win_condition = WinCondition::LAST_ALLIANCE;
    match.state.settings.fixed_wind = true;
    match.state.data.frame.physics_countdown = 5;
    static_cast<void>(start_sudden_death_pace(match.state, 20));
    ManagerTurnBlock& turn = match.manager().turn;
    turn.team = 1;
    turn.worm = 1;
    turn.turn_time_left_ms = 30'000;
    turn.round_time_left_ms = 20;
    match.team(1).block.has_turn = 1;
    match.worm(1, 1).block.has_turn = 1;
    update(match);
    CHECK(turn.round_time_left_ms == 0);
    CHECK(turn.sudden_death_turns == 0);
    CHECK(match.state.data.random.match_random == 0);

    // Between turns, with both teams' turns played.
    TestMatch between = out_of_round_time({.start = SuddenDeathStart::TEAM_TURNS, .turns = 1}, {1, 1});
    between.state.settings.win_condition = WinCondition::LAST_ALLIANCE;
    between.state.settings.fixed_wind = true;
    ManagerTurnBlock& after = between.manager().turn;
    after.turn_end_phase = 1;
    after.scheduler_team_count = 2;
    after.cursors.teams[0] = 1;
    after.cursors.teams[1] = 2;
    between.state.bt.sudden_death.turns = 2;
    update(between);
    CHECK(after.sudden_death == 1);
    CHECK(after.water_rise_pending == 1);
}

TEST_CASE("the round starts with its worms and teams counted, and no sudden death at once where turns are",
          "[manager][sudden death]") {
    setup::BuiltMatch built = wh::testing::synthetic_before_tree({.worms_per_team = 4});
    built.settings.round_seconds = 0;
    built.state.setup.bt.on = true;
    built.state.setup.bt.sudden_death = {.start = SuddenDeathStart::WORM_TURNS, .turns = 2};
    const ObjectId manager = construct_manager_base(built.state, built.settings);
    construct_manager(built.state, manager, built.settings);
    CHECK(built.state.objects.get<Manager>(manager).turn.sudden_death_turns == 0);
}
