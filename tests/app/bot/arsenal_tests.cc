// SPDX-License-Identifier: GPL-3.0-or-later
// The arsenal planner on the test match's first turn: a plan chosen within
// its budget, the same each time, that leaves the match its rehearsal said;
// the items it attacks with; and a turn judged by what it did to each side.
#include <bot_match.hh>
#include <crate_drop.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/choice.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/sim/checksum/match_checksum.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace wh::bot;

namespace {

// Enough for a few dozen plans, as the test match's worms stay down.
constexpr std::int64_t TEST_BUDGET = 150'000;

// Rock everywhere above the ground `place` stands on, but for a cave from 150
// pixels left of it to 150 right.
void cave_in(wh::sim::MatchState& state, Place place) {
    constexpr std::int32_t CAVE = 150;
    constexpr std::int32_t ROOF = 40;
    constexpr std::int32_t FLOOR = 8;
    wh::sim::CollisionMask& mask = state.landscape.mask;
    for (std::int32_t y = 0; y < place.y + FLOOR; ++y) {
        for (std::int32_t x = 0; x < mask.width; ++x) {
            if (y < place.y - ROOF || std::abs(x - place.x) > CAVE) {
                std::uint8_t& bits =
                    mask.rows.at((static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / 8));
                bits = static_cast<std::uint8_t>(bits | (1U << (x % 8)));
            }
        }
    }
}

// The record of `thought`'s turn played from `from`.
TurnRecord played(Moment from, const Thought& thought, Turn turn) {
    const TurnRecord begun = record_of(from.state, turn);
    from.record = &begun;
    return *rehearse(from, thought.plan, turn).rehearsal->record();
}

bool attacked(const TurnRecord& record) {
    return std::ranges::any_of(record.shots, [](const ShotFired& shot) { return is_attack(shot.weapon); });
}

}  // namespace

TEST_CASE("the planner attacks with the weapons, not the tools, the utilities or Skip Go", "[arsenal]") {
    CHECK(attacks_with(Weapon::BAZOOKA));
    CHECK(attacks_with(Weapon::SUPER_SHEEP));
    CHECK(attacks_with(Weapon::AIR_STRIKE));
    CHECK(attacks_with(Weapon::FIRE_PUNCH));
    CHECK_FALSE(attacks_with(Weapon::NONE));
    CHECK_FALSE(attacks_with(Weapon::NINJA_ROPE));
    CHECK_FALSE(attacks_with(Weapon::SKIP_GO));
    CHECK_FALSE(attacks_with(Weapon::INVISIBILITY));
    CHECK_FALSE(attacks_with(Weapon::MINE));
}

TEST_CASE("a turn thought through within its budget plays as its rehearsal said, and thinks the same again",
          "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought thought = think(from, match.turn, {.most_frames = TEST_BUDGET});
    REQUIRE_FALSE(thought.plan.steps.empty());
    CHECK((attacks_with(thought.weapon) || thought.weapon == Weapon::SKIP_GO));
    CHECK(thought.plans_tried > 1);
    CHECK(thought.frames >= TEST_BUDGET);
    CHECK(thought.frames < TEST_BUDGET + (std::int64_t{2} * MOST_REHEARSAL_FRAMES) + ROUND_END_FRAMES);

    const Rehearsed again = rehearse(from, thought.plan, match.turn);
    CHECK(again.checksum == thought.checksum);
    CHECK(again.after == thought.after);

    const Thought twice = think(from, match.turn, {.most_frames = TEST_BUDGET});
    CHECK(twice.plan.words == thought.plan.words);
    CHECK(twice.value == thought.value);
}

TEST_CASE("a bigger budget tunes the best plans: never worse than the coarse pass alone", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought small = think(from, match.turn, {.most_frames = TEST_BUDGET});
    const Thought big = think(from, match.turn, {.most_frames = 4 * TEST_BUDGET});
    CHECK(big.value >= small.value);
    CHECK(big.plans_tried > small.plans_tried);
}

TEST_CASE("with no budget the planner tries one plan, and plays it unless it costs the team more than a worm",
          "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const wh::sim::Worm* const worm = worm_of(state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    // A skipped turn leaves the worm where it stands.
    const std::int64_t skipped = position_value(state, match.turn);
    const Thought thought = think(match.moment(), match.turn, {.most_frames = 1});
    CHECK(thought.plans_tried >= 1);
    if (thought.weapon == Weapon::SKIP_GO) {
        CHECK(thought.plan.words == "skip the turn");
        CHECK(thought.value == skipped);
    } else {
        CHECK(thought.value >= -OWN_KILLED);
    }
}

TEST_CASE("a coarse set of plans is smaller than a drill's for the aimed items, the same for the others", "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    CHECK(coarse_plans(Weapon::BAZOOKA, Use::CHARGED, state, match.turn).size() <
          plans_for(Weapon::BAZOOKA, Use::CHARGED, state, match.turn, {}).size());
    CHECK(coarse_plans(Weapon::GRENADE, Use::CHARGED, state, match.turn).size() <
          plans_for(Weapon::GRENADE, Use::CHARGED, state, match.turn, {}).size());
    CHECK(coarse_plans(Weapon::SHEEP_LAUNCHER, Use::CHARGED, state, match.turn).size() == std::size_t{2} * 8 * 4 * 2);
    CHECK(coarse_plans(Weapon::SHOTGUN, Use::SHOT, state, match.turn).size() <
          plans_for(Weapon::SHOTGUN, Use::SHOT, state, match.turn, {}).size());
    CHECK(coarse_plans(Weapon::DYNAMITE, Use::PLACED, state, match.turn).size() ==
          plans_for(Weapon::DYNAMITE, Use::PLACED, state, match.turn, {}).size());
}

TEST_CASE("a turn counts the health and worms each side lost, and a side with no worm left", "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const std::int64_t covered = cover_value(state, match.turn);
    Before before = before_of(state, Weapon::BAZOOKA);
    CHECK(before.alive == alive_worms(state));
    CHECK(judge_turn(Weapon::BAZOOKA, before, state, match.turn) == covered - WASTED_VALUE);

    const std::size_t own = match.turn.team - 1;
    const std::size_t other = 1 - own;
    // As if each side had had 20 more points and one more worm before.
    for (std::size_t team = 0; team < 2; ++team) {
        before.health[team] += 20;
        before.alive[team] += 1;
    }

    CHECK(judge_turn(Weapon::BAZOOKA, before, state, match.turn) == (10 * 20) + 400 - (15 * 20) - 600 + covered);
    // The other side's worms all dead: their health and worms, and the side.
    auto after = std::make_unique<wh::sim::MatchState>(state);
    std::int64_t lost = 0;
    for (auto& enemy : after->data.teams.teams[other].worms) {
        lost += std::max(enemy.health, 0);
        enemy.health = 0;
    }

    const Before was = before_of(state, Weapon::BAZOOKA);
    CHECK(judge_turn(Weapon::BAZOOKA, was, *after, match.turn) ==
          (10 * lost) + (400 * std::int64_t{was.alive[other]}) + 3000 + cover_value(*after, match.turn));
}

TEST_CASE("judged by position, a turn counts where its worm stands, and a shot that hurts no one costs a little",
          "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const std::int64_t standing = position_value(state, match.turn);
    const Before before = before_of(state, Weapon::BAZOOKA);
    CHECK(judge_turn(Weapon::BAZOOKA, before, state, match.turn) == standing - WASTED_VALUE);
    // Moving the worm is no attack: nothing is wasted.
    CHECK(judge_turn(Weapon::SKIP_GO, before_of(state, Weapon::SKIP_GO), state, match.turn) == standing);

    // An enemy hurt: the shot did something.
    Before hurt = before;
    hurt.health[1 - (match.turn.team - 1)] += 5;
    CHECK(judge_turn(Weapon::BAZOOKA, hurt, state, match.turn) == (std::int64_t{10} * 5) + standing);
}

TEST_CASE("a turn that attacked counts its worm's cover, one that did not its next shot too", "[arsenal]") {
    const testing::BotMatch match;
    // The whole land gone, so that the enemy's worms and the turn's see each
    // other wherever they stand.
    const auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    std::ranges::fill(state->landscape.mask.rows, std::uint8_t{0});
    REQUIRE(setup_value(*state, match.turn) > 0);
    const Before before = before_of(*state, Weapon::BAZOOKA);
    CHECK(judge_turn(Weapon::BAZOOKA, before, *state, match.turn) == cover_value(*state, match.turn) - WASTED_VALUE);
    CHECK(judge_turn(Weapon::SKIP_GO, before_of(*state, Weapon::SKIP_GO), *state, match.turn) ==
          cover_value(*state, match.turn) + setup_value(*state, match.turn));

    // Whatever hurt the enemy was an attack.
    Before hurt = before_of(*state, Weapon::NINJA_ROPE);
    hurt.health[1 - (match.turn.team - 1)] += 5;
    CHECK(judge_turn(Weapon::NINJA_ROPE, hurt, *state, match.turn) ==
          (std::int64_t{10} * 5) + cover_value(*state, match.turn));
}

TEST_CASE("on Hard, damage counts for more the nearer it brings an enemy worm to its death, and a kill for more",
          "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const std::int64_t standing = position_value(state, match.turn);
    // Hard halves what standing is worth after an attack that hurt the enemy,
    // but not the pull toward the fight.
    const std::int64_t approach = approach_value(state, match.turn);
    const std::int64_t hard_standing = ((standing - approach) / 2) + approach + danger_value(state, match.turn.team);
    const std::uint32_t enemy = match.turn.team == 1 ? 2 : 1;
    const std::size_t first = (enemy - 1) * std::size_t{MOST_WORMS};
    const std::int32_t health = health_of(state, enemy, 1);
    REQUIRE(health > 0);

    // The enemy's first worm lost 5 points of its health.
    Before hurt = before_of(state, Weapon::BAZOOKA);
    hurt.health[enemy - 1] += 5;
    hurt.worm_health[first] += 5;
    CHECK(judge_turn(Weapon::BAZOOKA, hurt, state, match.turn) == (std::int64_t{10} * 5) + standing);
    CHECK(judge_turn(Weapon::BAZOOKA, hurt, state, match.turn, {.difficulty = Difficulty::HARD}) ==
          (std::int64_t{10} * 5) + (FINISH_VALUE * 5 / (health + 5)) + hard_standing);

    // A worm of the enemy's with 10 points left was killed: all its health
    // was taken.
    const std::size_t last = first + MOST_WORMS - 1;
    REQUIRE(state.data.teams.team_count >= enemy);
    REQUIRE(health_of(state, enemy, MOST_WORMS) <= 0);
    Before killed = before_of(state, Weapon::BAZOOKA);
    killed.health[enemy - 1] += 10;
    killed.alive[enemy - 1] += 1;
    killed.worm_health[last] = 10;
    CHECK(judge_turn(Weapon::BAZOOKA, killed, state, match.turn) == (std::int64_t{10} * 10) + 400 + standing);
    CHECK(judge_turn(Weapon::BAZOOKA, killed, state, match.turn, {.difficulty = Difficulty::HARD}) ==
          (std::int64_t{10} * 10) + 400 + FINISH_VALUE + HARD_KILLED + (KNOCKED_POINT * 10) + hard_standing);

    // The team's own worms count as much against: a worm for a worm is no
    // good trade.
    const std::size_t own_first = (match.turn.team - 1) * std::size_t{MOST_WORMS};
    const std::int32_t own_health = health_of(state, match.turn.team, 1);
    Before own = before_of(state, Weapon::SKIP_GO);
    own.worm_health[own_first] += 5;
    CHECK(judge_turn(Weapon::SKIP_GO, own, state, match.turn, {.difficulty = Difficulty::HARD}) ==
          standing + danger_value(state, match.turn.team) - (FINISH_VALUE * 5 / (own_health + 5)));
    CHECK(judge_turn(Weapon::SKIP_GO, own, state, match.turn) == standing);
    Before traded = killed;
    traded.health[match.turn.team - 1] += 10;
    traded.alive[match.turn.team - 1] += 1;
    traded.worm_health[own_first + MOST_WORMS - 1] = 10;
    CHECK(judge_turn(Weapon::BAZOOKA, traded, state, match.turn, {.difficulty = Difficulty::HARD}) ==
          (std::int64_t{10} * 10) + 400 + (KNOCKED_POINT * 10) - (OWN_POINT * 10) - OWN_KILLED + hard_standing);

    // One knocked off with all its health counts for the more of it.
    Before unhurt = killed;
    unhurt.health[enemy - 1] += 90;
    unhurt.worm_health[last] = 100;
    CHECK(judge_turn(Weapon::BAZOOKA, unhurt, state, match.turn, {.difficulty = Difficulty::HARD}) -
              judge_turn(Weapon::BAZOOKA, killed, state, match.turn, {.difficulty = Difficulty::HARD}) ==
          (10 + KNOCKED_POINT) * 90);

    // Two worms knocked off for one of the team's own beat a good hit that
    // costs nothing, and one for one does not.
    const auto hard = [&](const Before& before) {
        return judge_turn(Weapon::BAZOOKA, before, state, match.turn, {.difficulty = Difficulty::HARD});
    };
    Before hit = before_of(state, Weapon::BAZOOKA);
    hit.health[enemy - 1] += 45;
    hit.worm_health[first] += 45;
    Before one_for_one = unhurt;
    one_for_one.health[match.turn.team - 1] += 100;
    one_for_one.alive[match.turn.team - 1] += 1;
    one_for_one.worm_health[own_first + MOST_WORMS - 1] = 100;
    Before two_for_one = one_for_one;
    two_for_one.health[enemy - 1] += 100;
    two_for_one.alive[enemy - 1] += 1;
    two_for_one.worm_health[last - 1] = 100;
    CHECK(hard(two_for_one) > hard(hit));
    CHECK(hard(one_for_one) < hard(hit));
}

TEST_CASE("once a team's turns get nowhere, a shot or a way opened is worth more with each, and an old place less",
          "[arsenal][lull]") {
    const testing::BotMatch match;
    // The whole land gone: the turn's worm sees the enemy's.
    const auto open = std::make_unique<wh::sim::MatchState>(match.live->state());
    std::ranges::fill(open->landscape.mask.rows, std::uint8_t{0});
    REQUIRE(setup_value(*open, match.turn) > 0);
    const auto judged = [&match](Weapon weapon, const wh::sim::MatchState& state, const Lull& lull) {
        return judge_turn(weapon, before_of(state, weapon), state, match.turn, {.lull = lull});
    };
    const std::int64_t approach = approach_value(*open, match.turn);
    const std::int64_t stood = judged(Weapon::SKIP_GO, *open, {});
    CHECK(judged(Weapon::SKIP_GO, *open, {.turns = 1, .stood = {}}) == stood);
    CHECK(judged(Weapon::SKIP_GO, *open, {.turns = 4, .stood = {}}) ==
          stood + (3 * PATIENCE_SHOT) + (approach * 3 / 2));
    CHECK(judged(Weapon::SKIP_GO, *open, {.turns = 100, .stood = {}}) ==
          judged(Weapon::SKIP_GO, *open, {.turns = PATIENCE_TURNS + 1, .stood = {}}));
    // An attack that hurt nobody counts the shot it leaves too, but not after
    // one such turn alone.
    CHECK(judged(Weapon::BAZOOKA, *open, {.turns = 1, .stood = {}}) <
          judged(Weapon::SKIP_GO, *open, {.turns = 1, .stood = {}}) - WASTED_VALUE);
    CHECK(judged(Weapon::BAZOOKA, *open, {.turns = 4, .stood = {}}) ==
          judged(Weapon::SKIP_GO, *open, {.turns = 4, .stood = {}}) - WASTED_VALUE);

    // One that hurt the enemy is judged as ever.
    Before hurt = before_of(*open, Weapon::BAZOOKA);
    hurt.health[1 - (match.turn.team - 1)] += 20;
    CHECK(judge_turn(Weapon::BAZOOKA, hurt, *open, match.turn, {.lull = {.turns = 4, .stood = {}}}) ==
          judge_turn(Weapon::BAZOOKA, hurt, *open, match.turn));

    // Land everywhere: no shot from where one of the team's worms has stood.
    const auto shut = std::make_unique<wh::sim::MatchState>(match.live->state());
    std::ranges::fill(shut->landscape.mask.rows, std::uint8_t{0xFF});
    REQUIRE(setup_value(*shut, match.turn) == 0);
    const wh::sim::Worm* const worm = worm_of(*shut, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place at = place_of(*worm);
    const std::int64_t boxed = judged(Weapon::SKIP_GO, *shut, {.turns = 1, .stood = {}});
    CHECK(judged(Weapon::SKIP_GO, *shut, {.turns = 1, .stood = {{.x = at.x + STOOD_NEAR + 1, .y = at.y}}}) == boxed);
    CHECK(judged(Weapon::SKIP_GO, *shut, {.turns = 1, .stood = {{.x = at.x + 10, .y = at.y}}}) == boxed - STOOD_VALUE);
    // With a shot from there now, it is a place like any other.
    CHECK(judged(Weapon::SKIP_GO, *open, {.turns = 1, .stood = {at}}) ==
          judged(Weapon::SKIP_GO, *open, {.turns = 1, .stood = {}}));
}

TEST_CASE("a turn after one that got nowhere tries other plans, the same each time it is thought", "[arsenal][lull]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const ThinkOptions stuck{.most_frames = TEST_BUDGET, .taste = {.lull = {.turns = 3, .stood = {}}}, .workers = 4};
    const Thought first = think(from, match.turn, stuck);
    const Thought again = think(from, match.turn, stuck);
    REQUIRE_FALSE(first.plan.steps.empty());
    CHECK(again.plan.words == first.plan.words);
    CHECK(again.checksum == first.checksum);
    CHECK(again.value == first.value);
    CHECK(again.frames == first.frames);
    CHECK(rehearse(from, first.plan, match.turn).checksum == first.checksum);
    CHECK(think(from, match.turn, {.most_frames = TEST_BUDGET, .workers = 4}).frames != first.frames);
}

TEST_CASE("on Easy a turn is thought through for a share of the frames, the same each time", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought medium = think(from, match.turn, {.most_frames = TEST_BUDGET});
    const ThinkOptions easily{.most_frames = TEST_BUDGET, .taste = {.difficulty = Difficulty::EASY}};
    const Thought easy = think(from, match.turn, easily);
    REQUIRE_FALSE(easy.plan.steps.empty());
    CHECK(easy.frames < medium.frames / 2);
    CHECK(rehearse(from, easy.plan, match.turn).checksum == easy.checksum);
    const Thought twice = think(from, match.turn, easily);
    CHECK(twice.plan.words == easy.plan.words);
    CHECK(twice.value == easy.value);
}

TEST_CASE("hands that miss play the turn a little off, and its rehearsal says so", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const ThinkOptions sure{.most_frames = TEST_BUDGET, .taste = {.difficulty = Difficulty::EXPERT}, .misses = true};
    const ThinkOptions never{.most_frames = TEST_BUDGET, .taste = {.difficulty = Difficulty::EXPERT}};
    CHECK(think(from, match.turn, sure).checksum == think(from, match.turn, never).checksum);

    const ThinkOptions easily{.most_frames = TEST_BUDGET, .taste = {.difficulty = Difficulty::EASY}, .misses = true};
    const Thought missing = think(from, match.turn, easily);
    REQUIRE_FALSE(missing.plan.steps.empty());
    const Rehearsed again = rehearse(from, missing.plan, match.turn);
    CHECK(again.checksum == missing.checksum);
    CHECK(again.after == missing.after);
}

TEST_CASE("a personality counts what it cares about for more", "[arsenal]") {
    const testing::BotMatch match;
    const wh::sim::MatchState& state = match.live->state();
    const std::uint32_t enemy = match.turn.team == 1 ? 2 : 1;
    const std::size_t first = (enemy - 1) * std::size_t{MOST_WORMS};
    const std::int64_t approach = approach_value(state, match.turn);
    const std::int64_t standing = position_value(state, match.turn);
    const auto stood = [&](Personality personality) {
        return ((standing - approach) * weights_of(personality).standing / 100) + approach;
    };
    const auto judged = [&](const Before& before, Personality personality, Turn grudge = {}) {
        return judge_turn(Weapon::SKIP_GO, before, state, match.turn, {.personality = personality, .grudge = grudge}) -
               stood(personality);
    };

    // The enemy's first worm hurt.
    Before hurt = before_of(state, Weapon::SKIP_GO);
    hurt.health[enemy - 1] += 20;
    hurt.worm_health[first] += 20;
    CHECK(judged(hurt, Personality::BALANCED) == 200);
    CHECK(judged(hurt, Personality::RECKLESS) == 240);
    CHECK(judged(hurt, Personality::TACTICAL) == 200);
    // The one that hurt the team last, another of its team, and with none to
    // be after.
    CHECK(judged(hurt, Personality::VENGEFUL, {.team = enemy, .worm = 1}) == 200 + (20 * GRUDGE_POINT));
    CHECK(judged(hurt, Personality::VENGEFUL, {.team = enemy, .worm = 2}) == 200 + (20 * GRUDGE_TEAM_POINT));
    CHECK(judged(hurt, Personality::VENGEFUL) == 200);
    CHECK(judged(hurt, Personality::KNOCK_OFF_ARTIST) == 120 + (ARTIST_DANGER * danger_value(state, match.turn.team)));

    // The team's own worm hurt.
    Before own = before_of(state, Weapon::SKIP_GO);
    own.health[match.turn.team - 1] += 20;
    CHECK(judged(own, Personality::BALANCED) == -300);
    CHECK(judged(own, Personality::RECKLESS) == -105);
    CHECK(judged(own, Personality::TACTICAL) == -450);

    // A worm killed with 60 of its health left: a slot of the enemy's that
    // stands empty now.
    REQUIRE(health_of(state, enemy, MOST_WORMS) <= 0);
    Before killed = before_of(state, Weapon::SKIP_GO);
    killed.health[enemy - 1] += 60;
    killed.alive[enemy - 1] += 1;
    killed.worm_health[first + MOST_WORMS - 1] = 60;
    CHECK(judged(killed, Personality::BALANCED) == 600 + 400);
    CHECK(judged(killed, Personality::KNOCK_OFF_ARTIST) ==
          360 + 400 + (60 * ARTIST_POINT) + (ARTIST_DANGER * danger_value(state, match.turn.team)));
}

TEST_CASE("each turn that only moves the worm plays to its end, and a walk takes the worm along", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const wh::sim::Worm* const worm = worm_of(from.state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place start = place_of(*worm);
    const std::vector<Plan> plans = move_plans(from.state, match.turn);
    // Each way: the walks, two jumps and two backflips, and two walks with a
    // jump in them.
    CHECK(plans.size() == std::size_t{2} * (MOVE_WALKS.size() + 4 + 2));
    for (const Plan& plan : plans) {
        INFO(plan.words);
        CHECK(plan.words.ends_with(", then skip"));
        const Rehearsed done = rehearse(from, plan, match.turn);
        CHECK_FALSE(done.stopped);
        if (plan.words.starts_with("walk")) {
            const wh::sim::Worm* const moved = worm_of(done.rehearsal->state(), match.turn.team, match.turn.worm);
            REQUIRE(moved != nullptr);
            CHECK(place_of(*moved).x != start.x);
        }
    }
}

TEST_CASE("each crate of items taken is worth CRATE_VALUE", "[arsenal]") {
    const testing::BotMatch match;
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const std::int64_t standing = position_value(*state, match.turn);
    const Before before = before_of(*state, Weapon::SKIP_GO);
    CHECK(before.crates_taken == 0);
    CHECK(judge_turn(Weapon::SKIP_GO, before, *state, match.turn) == standing);
    auto& worms = state->data.teams.teams.at(match.turn.team - 1).worms;
    worms.at(match.turn.worm - 1).pickups_kind_1 = 1;
    CHECK(crates_taken(*state) == 1);
    CHECK(judge_turn(Weapon::SKIP_GO, before, *state, match.turn) == standing + CRATE_VALUE);
    // A crate a team's last worm left counts as one; a health crate only as
    // its health.
    worms.at(match.turn.worm - 1).pickups_kind_5 = 1;
    worms.at(match.turn.worm - 1).pickups_kind_2 = 1;
    CHECK(crates_taken(*state) == 2);
    CHECK(judge_turn(Weapon::SKIP_GO, before, *state, match.turn) == standing + (2 * CRATE_VALUE));
}

TEST_CASE(
    "at a player's pace the hands wait after choosing and before firing, a walk or none, but not in a rope's chain",
    "[arsenal]") {
    const Plan quick{.steps = {keys(ARROW_LEFT, 40), select(Weapon::BAZOOKA), face(1), aim(AIM_LEVEL),
                               hold(Key::SPACE, 20), select(Weapon::NINJA_ROPE), keys(ARROW_LEFT, 8), tap(Key::SPACE)},
                     .words = "a walk, a shot, then a rope's chain"};
    const Plan slow = paced(quick);
    CHECK(slow.words == quick.words);
    REQUIRE(slow.steps.size() == quick.steps.size() + 3);
    CHECK(slow.steps[1].what == Do::SELECT);
    CHECK(slow.steps[2].what == Do::WAIT);
    CHECK(slow.steps[2].a == PACE_CHOSEN);
    CHECK(slow.steps[2].b == PACE_PAUSE);
    CHECK(slow.steps[5].what == Do::WAIT);
    CHECK(slow.steps[5].a == PACE_FIRE);
    CHECK(slow.steps[5].b == PACE_PAUSE);
    CHECK(slow.steps[6].what == Do::HOLD);
    CHECK(slow.steps[8].a == PACE_CHOSEN);
    CHECK(slow.steps.back().what == Do::TAP);
    CHECK(paced(Plan{.steps = {click()}, .words = ""}).steps.front().a == PACE_FIRE);

    // A thought at a player's pace is the quick one, paced where its
    // rehearsal ends the same, and plays as its rehearsal says.
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought at_speed = think(from, match.turn, {.most_frames = TEST_BUDGET});
    const Thought thought = think(from, match.turn, {.most_frames = TEST_BUDGET, .paced = true});
    REQUIRE_FALSE(thought.plan.steps.empty());
    CHECK(thought.plan.words == at_speed.plan.words);
    CHECK(thought.after == at_speed.after);
    CHECK(thought.plans_tried == at_speed.plans_tried + 1);
    const bool slowed = std::ranges::any_of(
        thought.plan.steps, [](const Step& step) { return step.what == Do::WAIT && step.b == PACE_PAUSE; });
    CHECK((slowed || thought.plan.steps.size() == at_speed.plan.steps.size()));
    CHECK(rehearse(from, thought.plan, match.turn).checksum == thought.checksum);
}

TEST_CASE("the enemy's reply costs the team what its worst shot takes, and the team's own turn costs nothing",
          "[arsenal]") {
    const testing::BotMatch match;
    const Moment at = match.moment();
    // The turn's team shoots at the other: the other's cost.
    const std::uint32_t other = match.turn.team == 1 ? 2 : 1;
    std::int64_t frames = 0;
    const std::int64_t cost = reply_cost(at, other, TEST_BUDGET, &frames);
    CHECK(cost >= 0);
    CHECK(frames > 0);
    CHECK(reply_cost(at, other, TEST_BUDGET) == cost);
    // A shot or two only, within a frame's budget: never more than all of them.
    std::int64_t few = 0;
    CHECK(reply_cost(at, other, 1, &few) <= cost);
    CHECK(few > 0);
    CHECK(few < frames);
    CHECK(reply_cost(at, match.turn.team, TEST_BUDGET) == 0);
}

TEST_CASE("a turn weighed against the enemy's replies keeps within its budget and plays as its rehearsal said",
          "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought thought = think(from, match.turn, {.most_frames = TEST_BUDGET, .weigh_replies = true});
    REQUIRE_FALSE(thought.plan.steps.empty());
    CHECK(thought.plans_tried > 1);
    // The search spends its share in full; the replies may need less of theirs.
    CHECK(thought.frames >= TEST_BUDGET - (TEST_BUDGET / REPLY_SHARE));
    CHECK(thought.frames < TEST_BUDGET + (std::int64_t{4} * MOST_REHEARSAL_FRAMES) + ROUND_END_FRAMES);

    const Rehearsed again = rehearse(from, thought.plan, match.turn);
    CHECK(again.checksum == thought.checksum);
    CHECK(again.after == thought.after);
}

TEST_CASE("on many workers a turn is thought the same as on one", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    constexpr std::size_t MANY = 4;
    // The rope's turns and the misses each plan is weighed with too.
    const bool ends = GENERATE(false, true);
    ThinkOptions options{.most_frames = TEST_BUDGET, .rope = ends, .misses = ends};
    const Thought alone = think(from, match.turn, options);
    options.workers = MANY;
    const Thought together = think(from, match.turn, options);
    CHECK(together.plan.words == alone.plan.words);
    CHECK(together.value == alone.value);
    CHECK(together.checksum == alone.checksum);
    CHECK(together.plans_tried == alone.plans_tried);
    CHECK(together.frames == alone.frames);
}

TEST_CASE("a turn with a reasonable attack takes one, rather than only moving the worm", "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought thought = think(from, match.turn, {.most_frames = TEST_BUDGET});
    CHECK(attacks_with(thought.weapon));
    CHECK(reasonable_attack(healths(from.state), thought.after, sides_of(from.state), match.turn));
}

TEST_CASE("a turn with no weapon to attack with gains its worm something, and is not spent walking to and fro",
          "[arsenal]") {
    const testing::BotMatch match;
    // The worm in a cave wide enough to walk about in, and nothing left but a
    // Blow Torch: a walk to and fro gains nothing, a tunnel does.
    const auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const Moment from = match.moment();
    const wh::sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    cave_in(*state, place_of(*worm));

    for (wh::sim::AllianceInventory& inventory : state->data.teams.inventories) {
        for (std::size_t item = 0; item < inventory.counts.size(); ++item) {
            const Weapon weapon = static_cast<Weapon>(item);
            inventory.counts[item] = weapon == Weapon::BLOW_TORCH || weapon == Weapon::SKIP_GO ? 1 : 0;
        }
    }

    const Moment walled{.state = *state,
                        .input = from.input,
                        .devices = from.devices,
                        .now_ms = from.now_ms,
                        .timing = from.timing,
                        .online = from.online,
                        .luck = from.luck};
    const Thought thought = think(walled, match.turn, {.most_frames = TEST_BUDGET});
    REQUIRE_FALSE(thought.plan.steps.empty());
    const Rehearsed played = rehearse(walled, thought.plan, match.turn);
    const wh::sim::MatchState& after = played.rehearsal->state();
    const bool gained = approach_value(after, match.turn) > approach_value(*state, match.turn) ||
                        shelter_value(after, match.turn) > shelter_value(*state, match.turn) ||
                        setup_value(after, match.turn) > setup_value(*state, match.turn);
    INFO(thought.plan.words);
    CHECK(gained);
}

namespace {

// A clock that is always out of time.
class OutOfTime final : public ThinkClock {
public:
    [[nodiscard]] std::int64_t ms_left() const override { return 0; }
};

// A clock that moves a millisecond each time it is read, from `ms` left.
class Ticking final : public ThinkClock {
public:
    explicit Ticking(std::int64_t ms) : left_(ms) {}

    [[nodiscard]] std::int64_t ms_left() const override { return left_--; }

private:
    mutable std::int64_t left_;
};

}  // namespace

TEST_CASE("a thought out of time before it judged a plan still plays one: the nearest shots and the rough plans",
          "[arsenal]") {
    const testing::BotMatch match;
    const OutOfTime clock;
    const Thought thought = think(match.moment(), match.turn, {.most_frames = TEST_BUDGET, .clock = &clock});
    REQUIRE_FALSE(thought.plan.steps.empty());
    CHECK(thought.weapon != Weapon::NONE);
    CHECK(thought.frames <= RESCUE_FRAMES + (std::int64_t{2} * MOST_REHEARSAL_FRAMES) + ROUND_END_FRAMES);

    const Rehearsed again = rehearse(match.moment(), thought.plan, match.turn);
    CHECK(again.after == thought.after);
}

TEST_CASE("with a clock, the thought rehearses what its time holds at its pace, not its whole budget", "[arsenal]") {
    const testing::BotMatch match;
    const Thought untimed = think(match.moment(), match.turn, {.most_frames = TEST_BUDGET, .rope = true});
    const Ticking clock(300);
    const Thought timed =
        think(match.moment(), match.turn, {.most_frames = TEST_BUDGET, .clock = &clock, .rope = true});
    REQUIRE_FALSE(timed.plan.steps.empty());
    CHECK(timed.frames < untimed.frames);

    const Rehearsed again = rehearse(match.moment(), timed.plan, match.turn);
    CHECK(again.after == timed.after);
}

TEST_CASE("a plan is lawful where it keeps the rules asked for, and any is where no record is kept", "[arsenal]") {
    const testing::BotMatch match;
    Moment from = match.moment();
    const Plan shot = coarse_plans(Weapon::BAZOOKA, Use::CHARGED, from.state, match.turn).front();
    const RuleSet roper = rules_of(SchemeRules::ROPER);
    CHECK(lawful(roper, rehearse(from, shot, match.turn)));
    const TurnRecord begun = record_of(from.state, match.turn);
    from.record = &begun;
    CHECK_FALSE(lawful(roper, rehearse(from, shot, match.turn)));
    CHECK(lawful({}, rehearse(from, shot, match.turn)));
    CHECK(lawful(roper, rehearse(from, {}, match.turn)));
}

TEST_CASE("without rules the planner attacks; asked for a crate first with none on the map, it moves or skips",
          "[arsenal]") {
    const testing::BotMatch match;
    const Moment from = match.moment();
    const Thought freely = think(from, match.turn, {.most_frames = TEST_BUDGET});
    CHECK(attacked(played(from, freely, match.turn)));

    for (const SchemeRules scheme : {SchemeRules::SHOPPER, SchemeRules::ROPER}) {
        const Thought ruled = think(from, match.turn, {.most_frames = TEST_BUDGET, .rules = rules_of(scheme)});
        // The worm does not stand idle for want of a lawful attack.
        CHECK_FALSE(ruled.plan.steps.empty());
        const TurnRecord record = played(from, ruled, match.turn);
        CHECK_FALSE(attacked(record));
    }
}

TEST_CASE("the turn thought through by the BnG's or the Fort's rules breaks none, hands that miss or not",
          "[arsenal]") {
    const testing::BotMatch match;
    Moment from = match.moment();
    const TurnRecord begun = record_of(from.state, match.turn);
    for (const SchemeRules scheme : {SchemeRules::BNG, SchemeRules::FORT}) {
        for (const bool misses : {false, true}) {
            const RuleSet rules = rules_of(scheme);
            const Thought thought =
                think(match.moment(), match.turn,
                      {.most_frames = TEST_BUDGET, .misses = misses, .paced = true, .rules = rules});
            REQUIRE_FALSE(thought.plan.steps.empty());
            from.record = &begun;
            CHECK(lawful(rules, rehearse(from, thought.plan, match.turn)));
        }
    }
}

TEST_CASE("with the crate its rules ask for in reach, the planner takes it, and attacks only after", "[arsenal]") {
    const testing::BotMatch match;
    const auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    const wh::sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    constexpr std::int32_t STEPS_AWAY = 40;
    const Place stands = place_of(*worm);
    testing::drop_crate(*state, {.x = stands.x - STEPS_AWAY, .y = stands.y}, wh::sim::CrateKind::WEAPON);
    const Moment live = match.moment();
    const Moment from{.state = *state, .input = live.input, .devices = live.devices, .now_ms = live.now_ms};
    // The crate alone, with attacks from anywhere: the test match's worm is
    // near no ledge to rope from.
    const RuleSet rules{.crate = CrateFirst::WEAPON};
    for (const bool rope : {false, true}) {
        const Thought thought =
            think(from, match.turn, {.most_frames = 4 * TEST_BUDGET, .rope = rope, .workers = 2, .rules = rules});
        const TurnRecord record = played(from, thought, match.turn);
        INFO(thought.plan.words << ", value " << thought.value << ", " << thought.plans_tried << " plans, "
                                << thought.frames);
        CHECK_FALSE(owes_crate(rules, record));
        CHECK(attacked(record));
        CHECK(rehearse(from, thought.plan, match.turn).after == thought.after);
    }

    const Thought shopping =
        think(from, match.turn, {.most_frames = TEST_BUDGET, .rope = true, .rules = rules_of(SchemeRules::SHOPPER)});
    CHECK_FALSE(owes_crate(rules, played(from, shopping, match.turn)));
}
