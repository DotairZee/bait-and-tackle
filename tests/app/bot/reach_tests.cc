// SPDX-License-Identifier: GPL-3.0-or-later
// The places the test match's worm can get to, each with the keys that take
// the worm there, played from the match as it stood. The test game folder's
// worms have no pictures, so a jump never leaves its wind-up there: these
// places are walked to.
#include <bot_match.hh>
#include <crate_drop.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/reach.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/sim/checksum/match_checksum.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>

using namespace wh::bot;

namespace {

constexpr std::int32_t LONGEST = 500;
constexpr std::int64_t FRAMES = 30'000;

bool enough(std::int64_t frames) { return frames >= FRAMES; }

// The match once `spot`'s keys have been pressed from `from`.
std::uint32_t checksum_at(const Moment& from, const Spot& spot, Turn turn) {
    Rehearsal copy(from);
    Hands hands({.steps = spot.steps, .words = {}}, turn);
    for (std::int32_t frame = 0; frame < spot.frames; ++frame) {
        copy.frame(hands);
    }

    CHECK(hands.idle());
    return wh::sim::match_checksum(copy.state());
}

}  // namespace

TEST_CASE("the places a worm walks to are where their keys take it", "[reach]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Reach found = reach(from, match.turn, {.longest = LONGEST, .enough = enough});
    REQUIRE(found.spots.size() > 4);
    CHECK(found.tried > 4);
    CHECK(found.spots.front().steps.empty());
    CHECK(std::ranges::any_of(found.spots, [](const Spot& spot) { return spot.words.contains("walk left"); }));
    for (const Spot& spot : found.spots) {
        INFO(spot.words);
        CHECK(spot.frames <= LONGEST);
        CHECK(spot.cost == 0);
        CHECK(playing_team(spot.copy->state()) == match.turn.team);
        CHECK(checksum_at(from, spot, match.turn) == wh::sim::match_checksum(spot.copy->state()));
    }
}

TEST_CASE("the places are the same on many workers, and none are found once there are frames enough", "[reach]") {
    const testing::BotMatch match;
    const Reach one = reach(match.moment(), match.turn, {.longest = LONGEST, .enough = enough});
    const Reach many = reach(match.moment(), match.turn, {.longest = LONGEST, .enough = enough, .workers = 4});
    REQUIRE(many.spots.size() == one.spots.size());
    CHECK(std::ranges::equal(one.spots, many.spots, {}, &Spot::words, &Spot::words));

    const Reach none =
        reach(match.moment(), match.turn, {.longest = LONGEST, .enough = [](std::int64_t /*frames*/) { return true; }});
    CHECK(none.spots.size() == 1);
}

TEST_CASE("a team that travels finds more places, and nobody any in another's turn", "[reach]") {
    const testing::BotMatch match;
    const Reach travelled = reach(match.moment(), match.turn, {.longest = LONGEST, .travels = true, .enough = enough});
    CHECK_FALSE(travelled.spots.empty());
    const Turn other{.team = match.turn.team == 1 ? 2U : 1U, .worm = 1};
    CHECK(reach(match.moment(), other, {.longest = LONGEST, .enough = enough}).spots.empty());
}

TEST_CASE("asked for a crate first, a place reached with the crate taken is another than the same place without",
          "[reach]") {
    const testing::BotMatch match;
    const auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const wh::sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place stands = place_of(*worm);
    constexpr std::int32_t STEPS_AWAY = 40;
    testing::drop_crate(*state, {.x = stands.x - STEPS_AWAY, .y = stands.y}, wh::sim::CrateKind::HEALTH);
    const Moment live = match.moment();
    const TurnRecord begun = record_of(*state, match.turn);
    const Moment from{
        .state = *state, .input = live.input, .devices = live.devices, .now_ms = live.now_ms, .record = &begun};

    const auto taken_among = [](const Reach& found, const RuleSet& rules) {
        return std::ranges::count_if(found.spots,
                                     [&rules](const Spot& spot) { return !owes_crate(rules, *spot.copy->record()); });
    };
    const RuleSet roper = rules_of(SchemeRules::ROPER);
    const Reach found = reach(from, match.turn, {.longest = LONGEST, .enough = enough, .rules = roper});
    CHECK(taken_among(found, roper) > 0);
    CHECK(std::ranges::any_of(found.spots, [&](const Spot& taken) {
        return !owes_crate(roper, *taken.copy->record()) && std::ranges::any_of(found.spots, [&](const Spot& other) {
            return owes_crate(roper, *other.copy->record()) && distance(taken.at, other.at) < 2 * SPOT_SQUARE;
        });
    }));

    // A health crate is not the one a Shopper asks for.
    const RuleSet shopper = rules_of(SchemeRules::SHOPPER);
    CHECK(taken_among(reach(from, match.turn, {.longest = LONGEST, .enough = enough, .rules = shopper}), shopper) == 0);
}

TEST_CASE("by a Fort's rules no place is over the middle of the map", "[reach]") {
    const testing::BotMatch match;
    Moment from = match.moment();
    TurnRecord begun = record_of(from.state, match.turn);
    from.record = &begun;
    const RuleSet fort = rules_of(SchemeRules::FORT);
    const Reach found = reach(from, match.turn, {.longest = LONGEST, .enough = enough, .rules = fort});
    for (const Spot& spot : found.spots) {
        INFO(spot.words);
        CHECK_FALSE(breach(fort, *spot.copy->record(), spot.copy->state()).has_value());
    }
}
