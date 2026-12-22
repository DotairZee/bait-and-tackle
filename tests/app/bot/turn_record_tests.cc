// SPDX-License-Identifier: GPL-3.0-or-later
// What a rehearsal records of the turn it plays: the crates taken, the shots
// and how the worm stood at each, their flights, and where the worm went.
#include <bot_match.hh>
#include <crate_drop.hh>

#include <wh/bot/choice.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/sim/state/crate_kind.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

using namespace wh::bot;

namespace {

constexpr std::int32_t FUSE_MS = 3000;

// The grenade thrown up a little, level or steep.
Plan grenade(std::int32_t degrees, std::int32_t power) {
    return {.steps = {select(Weapon::GRENADE), face(1), aim(AIM_LEVEL + (degrees * AIM_DEGREE)),
                      tap(DIGIT_KEYS[FUSE_MS / 1000]), hold(Key::SPACE, power)},
            .words = "grenade"};
}

}  // namespace

TEST_CASE("a rehearsal keeps a record only where the moment it copies has one, and plays the same with it",
          "[record]") {
    const testing::BotMatch match;
    Moment from = match.moment();
    const Rehearsed plain = rehearse(from, grenade(45, 20), match.turn);
    CHECK(plain.rehearsal->record() == nullptr);

    const TurnRecord begun = record_of(from.state, match.turn);
    from.record = &begun;
    const Rehearsed kept = rehearse(from, grenade(45, 20), match.turn);
    REQUIRE(kept.rehearsal->record() != nullptr);
    CHECK(kept.checksum == plain.checksum);
    CHECK(kept.frames == plain.frames);
    // The record it went on from is as it was.
    CHECK(begun.shots.empty());
    CHECK(begun.frames == 0);
}

TEST_CASE("a thrown bomb is recorded with its fuse, its flight and how long it lay still", "[record]") {
    const testing::BotMatch match;
    Moment from = match.moment();
    const TurnRecord begun = record_of(from.state, match.turn);
    from.record = &begun;
    const Rehearsed done = rehearse(from, grenade(60, 10), match.turn);
    const TurnRecord& record = *done.rehearsal->record();
    REQUIRE(record.shots.size() == 1);
    const ShotFired& shot = record.shots.front();
    CHECK(shot.weapon == Weapon::GRENADE);
    CHECK_FALSE(wh::sim::keeps_weapon_control(shot.from));
    CHECK(shot.frame > 0);
    CHECK(shot.frame < record.frames);
    CHECK(shot.fuse_ms == FUSE_MS);
    CHECK_FALSE(shot.low_gravity);
    // In flight for its fuse, a step of 20 ms at a time.
    CHECK(shot.flight.size() > 100);
    CHECK(distance(shot.flight.front(), record.start) < 40);
    CHECK(shot.rested >= 0);
    CHECK(shot.rested < static_cast<std::int32_t>(shot.flight.size()));
    CHECK(record.crates.empty());
    CHECK(record.health == healths(from.state));
}

TEST_CASE("a grenade dropped at the worm's feet lies still before it goes off, which the BnG rules refuse",
          "[record]") {
    const testing::BotMatch match;
    Moment from = match.moment();
    const TurnRecord begun = record_of(from.state, match.turn);
    from.record = &begun;
    const Rehearsed done = rehearse(from, grenade(-60, 1), match.turn);
    const TurnRecord& record = *done.rehearsal->record();
    REQUIRE(record.shots.size() == 1);
    CHECK(record.shots.front().rested >= SITTER_FRAMES);
    CHECK(breach(rules_of(SchemeRules::BNG), record, done.rehearsal->state()) == Breach::SITTER);
}

TEST_CASE("a crate walked over is recorded before the shot fired after it, through copies of copies", "[record]") {
    const testing::BotMatch match;
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const Place at = place_of(*worm_of(*state, match.turn.team, match.turn.worm));
    testing::drop_crate(*state, {.x = at.x + 50, .y = at.y - 16}, wh::sim::CrateKind::HEALTH);
    testing::drop_crate(*state, {.x = at.x - 50, .y = at.y - 16}, wh::sim::CrateKind::WEAPON, Weapon::BANANA_BOMB);
    const Moment live = match.moment();
    const TurnRecord begun = record_of(*state, match.turn);
    const Moment from{.state = *state,
                      .input = live.input,
                      .devices = live.devices,
                      .now_ms = live.now_ms,
                      .timing = live.timing,
                      .record = &begun};
    for (const std::int32_t way : {-1, 1}) {
        Rehearsal walked(from);
        Hands hands({.steps = {keys(way < 0 ? ARROW_LEFT : ARROW_RIGHT, 80), keys(0, 2)}, .words = {}}, match.turn);
        while (!hands.idle()) {
            walked.frame(hands);
        }

        REQUIRE(walked.record() != nullptr);
        REQUIRE(walked.record()->crates.size() == 1);
        CHECK(walked.record()->crates.front().kind ==
              (way < 0 ? wh::sim::CrateKind::WEAPON : wh::sim::CrateKind::HEALTH));
        CHECK((way < 0 ? walked.record()->leftmost < at.x - 10 : walked.record()->rightmost > at.x + 10));

        const Rehearsed fired = rehearse(walked.moment(), grenade(45, 20), match.turn);
        const TurnRecord& record = *fired.rehearsal->record();
        REQUIRE(record.crates.size() == 1);
        REQUIRE(record.shots.size() == 1);
        CHECK(record.crates.front().frame < record.shots.front().frame);
    }
}

TEST_CASE("the health each team lost is counted from the turn's start, and its side by where its worms stand",
          "[record]") {
    const testing::BotMatch match;
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const TurnRecord record = record_of(*state, match.turn);
    CHECK(std::ranges::all_of(lost_since(record, *state), [](std::int32_t lost) { return lost == 0; }));
    state->data.teams.teams[0].worms[0].health -= 30;
    CHECK(lost_since(record, *state) == std::vector<std::int32_t>{30, 0});

    const std::uint32_t other = 3 - match.turn.team;
    const TurnRecord theirs = record_of(match.live->state(), {.team = other, .worm = 1});
    CHECK(record.own_way * theirs.own_way == -1);
    // A worm that is not there has no place and no side.
    CHECK(record_of(*state, {.team = match.turn.team, .worm = MOST_WORMS}).own_way == 0);
}
