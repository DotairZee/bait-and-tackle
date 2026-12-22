// SPDX-License-Identifier: GPL-3.0-or-later
// The rules players agree on for a scheme, each kept by one turn's record
// and broken by another's.
#include <bot_match.hh>
#include <crate_drop.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/ids/teams.hh>
#include <wh/sim/state/crate_kind.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

using namespace wh::bot;
using wh::sim::CrateKind;

namespace {

constexpr std::int32_t GRENADE_FUSE_MS = 3000;

// The test match at the start of its turn, a third team of two worms put on
// the books beside its two, each team a side of its own, and a record to
// write what the turn did in. The third team has no worms on the map.
struct Ruled {
    Ruled() : state(std::make_unique<wh::sim::MatchState>(match.live->state())) {
        state->data.teams.team_count = 3;
        state->settings.roster.at(2).alliance = 2;
        state->data.teams.teams[2].worm_count = 2;
        state->data.teams.teams[2].worms[0].health = 100;
        state->data.teams.teams[2].worms[1].health = 100;
        other = 3 - match.turn.team;
        record = record_of(*state, match.turn);
    }

    void hurt(std::uint32_t team, std::int32_t points) const {
        state->data.teams.teams[team - 1].worms[0].health -= points;
    }

    ShotFired& fired(Weapon weapon, WormState from = WormState::FIRING) {
        record.frames += 100;
        return record.shots.emplace_back(
            ShotFired{.weapon = weapon, .from = from, .frame = record.frames, .flight = {}});
    }

    void took(CrateKind kind) {
        record.frames += 100;
        record.crates.push_back({.kind = kind, .frame = record.frames});
    }

    [[nodiscard]] std::optional<Breach> judged(const RuleSet& rules) const { return breach(rules, record, *state); }

    testing::BotMatch match;
    std::unique_ptr<wh::sim::MatchState> state;
    std::uint32_t other = 0;
    TurnRecord record;
};

}  // namespace

TEST_CASE("no rules ask for nothing, and each scheme's are a set of values", "[rules]") {
    CHECK_FALSE(RuleSet{}.any());
    CHECK_FALSE(rules_of(SchemeRules::NONE).any());
    for (const SchemeRules scheme : {SchemeRules::SHOPPER, SchemeRules::ROPER, SchemeRules::FORT, SchemeRules::BNG}) {
        CHECK(rules_of(scheme).any());
    }

    CHECK(rules_of(SchemeRules::SHOPPER) ==
          RuleSet{.crate = CrateFirst::WEAPON, .from_rope = true, .target = Target::LEADER});
    CHECK(rules_of(SchemeRules::ROPER) == RuleSet{.crate = CrateFirst::HEALTH, .from_rope = true});
    Ruled turn;
    turn.fired(Weapon::BAZOOKA);
    turn.hurt(turn.other, 50);
    CHECK_FALSE(turn.judged({}).has_value());
}

TEST_CASE("a crate before the attack: the kind asked for, and taken first", "[rules]") {
    const RuleSet weapon{.crate = CrateFirst::WEAPON};
    const RuleSet health{.crate = CrateFirst::HEALTH};
    Ruled none;
    none.fired(Weapon::SHOTGUN);
    CHECK(none.judged(weapon) == Breach::NO_CRATE);

    Ruled after;
    after.fired(Weapon::SHOTGUN);
    after.took(CrateKind::WEAPON);
    CHECK(after.judged(weapon) == Breach::NO_CRATE);

    for (const CrateKind kind : {CrateKind::WEAPON, CrateKind::UTILITY, CrateKind::WEAPONS}) {
        Ruled first;
        first.took(kind);
        first.fired(Weapon::SHOTGUN);
        CHECK_FALSE(first.judged(weapon).has_value());
        CHECK(first.judged(health) == Breach::NO_CRATE);
        CHECK(owes_crate(health, first.record));
        CHECK_FALSE(owes_crate(weapon, first.record));
    }

    Ruled healed;
    healed.took(CrateKind::HEALTH);
    healed.fired(Weapon::SHOTGUN);
    CHECK(healed.judged(weapon) == Breach::NO_CRATE);
    CHECK_FALSE(healed.judged(health).has_value());
    CHECK_FALSE(asked_for(CrateFirst::NOT_ASKED, CrateKind::WEAPON));
}

TEST_CASE("the items that move the worm, the utilities and Skip Go need no crate, nor a knock with the rope",
          "[rules]") {
    const RuleSet shopper = rules_of(SchemeRules::SHOPPER);
    Ruled turn;
    for (const Weapon item : {Weapon::NINJA_ROPE, Weapon::JET_PACK, Weapon::TELEPORT, Weapon::GIRDER,
                              Weapon::LOWGRAVITY, Weapon::SKIP_GO, Weapon::FREEZE, Weapon::BLOW_TORCH}) {
        turn.fired(item);
    }

    CHECK_FALSE(turn.judged(shopper).has_value());
    // A tunnel burned through an enemy worm is an attack.
    turn.hurt(turn.other, 10);
    CHECK(turn.judged(shopper) == Breach::NO_CRATE);

    Ruled knock;
    knock.fired(Weapon::NINJA_ROPE);
    knock.hurt(knock.other, 10);
    CHECK_FALSE(knock.judged(shopper).has_value());
}

TEST_CASE("an attack from the rope or the parachute, but for the weapons that cannot be used there", "[rules]") {
    const RuleSet rules{.from_rope = true};
    for (const Weapon weapon :
         {Weapon::BAZOOKA, Weapon::GRENADE, Weapon::MINE, Weapon::DYNAMITE, Weapon::AIR_STRIKE, Weapon::EARTH_QUAKE}) {
        Ruled ground;
        ground.fired(weapon);
        CHECK(ground.judged(rules) == Breach::NOT_FROM_ROPE);
        CHECK(usable_hanging(*ground.state, weapon));
        CHECK_FALSE(may_attack(rules, ground.record, *ground.state, weapon, false));
        CHECK(may_attack(rules, ground.record, *ground.state, weapon, true));
        for (const WormState from : {WormState::NINJA_ROPE, WormState::PARACHUTE}) {
            Ruled hung;
            hung.fired(weapon, from);
            CHECK_FALSE(hung.judged(rules).has_value());
        }

        Ruled packed;
        packed.fired(weapon, WormState::JET_PACK);
        CHECK(packed.judged(rules) == Breach::NOT_FROM_ROPE);
    }

    for (const Weapon weapon : {Weapon::SHOTGUN, Weapon::UZI, Weapon::LONGBOW, Weapon::FLAME_THROWER,
                                Weapon::FIRE_PUNCH, Weapon::PROD, Weapon::NINJA_ROPE}) {
        Ruled ground;
        ground.fired(weapon);
        CHECK_FALSE(ground.judged(rules).has_value());
        CHECK_FALSE(usable_hanging(*ground.state, weapon));
        CHECK(may_attack(rules, ground.record, *ground.state, weapon, false));
    }

    Ruled owing;
    CHECK_FALSE(may_attack(rules_of(SchemeRules::SHOPPER), owing.record, *owing.state, Weapon::SHOTGUN, false));
}

TEST_CASE("the leader is hit, others with it or not, only with three sides alive or more", "[rules]") {
    const RuleSet rules{.target = Target::LEADER};
    Ruled turn;
    // The third team has the most health but for the turn's own.
    turn.state->data.teams.teams[2].worms[0].health += 1000;
    turn.record = record_of(*turn.state, turn.match.turn);
    CHECK(fair_targets(rules, turn.record, *turn.state) == std::vector<std::uint32_t>{3});
    turn.fired(Weapon::SHOTGUN);
    // A shot that hurts nobody hits nobody it should not.
    CHECK_FALSE(turn.judged(rules).has_value());
    turn.hurt(turn.other, 20);
    CHECK(turn.judged(rules) == Breach::NOT_THE_LEADER);
    turn.hurt(3, 1);
    CHECK_FALSE(turn.judged(rules).has_value());

    // Level, either is the leader.
    Ruled level;
    level.state->data.teams.teams[2].worms[0].health =
        healths(*level.state)[level.other - 1] - level.state->data.teams.teams[2].worms[1].health;
    level.record = record_of(*level.state, level.match.turn);
    CHECK(fair_targets(rules, level.record, *level.state).size() == 2);

    // Two sides alive: the third team an ally.
    Ruled allied;
    allied.state->settings.roster.at(2).alliance =
        allied.state->settings.roster.at(allied.match.turn.team - 1).alliance;
    allied.record = record_of(*allied.state, allied.match.turn);
    allied.fired(Weapon::SHOTGUN);
    allied.hurt(allied.other, 20);
    CHECK(fair_targets(rules, allied.record, *allied.state) == std::vector{allied.other});
    CHECK_FALSE(allied.judged(rules).has_value());
}

TEST_CASE("the leader is found among more sides than WA's six", "[rules]") {
    const RuleSet rules{.target = Target::LEADER};
    Ruled turn;
    turn.state->settings.roster.at(2).alliance = std::int8_t{wh::ids::TEAM_COLOURS - 1};
    turn.state->data.teams.teams[2].worms[0].health += 1000;
    turn.record = record_of(*turn.state, turn.match.turn);
    CHECK(fair_targets(rules, turn.record, *turn.state) == std::vector<std::uint32_t>{3});
}

TEST_CASE("the last side is not hit alone", "[rules]") {
    const RuleSet rules{.target = Target::NOT_LAST};
    Ruled turn;
    turn.state->data.teams.teams[2].worms[0].health = 5;
    turn.state->data.teams.teams[2].worms[1].health = 5;
    turn.record = record_of(*turn.state, turn.match.turn);
    CHECK(fair_targets(rules, turn.record, *turn.state) == std::vector{turn.other});
    turn.fired(Weapon::SHOTGUN);
    turn.hurt(3, 5);
    CHECK(turn.judged(rules) == Breach::ONLY_THE_LAST);
    turn.hurt(turn.other, 5);
    CHECK_FALSE(turn.judged(rules).has_value());
}

TEST_CASE("a worm keeps to its own side of the map, and one across it already goes no farther", "[rules]") {
    const RuleSet rules = rules_of(SchemeRules::FORT);
    Ruled turn;
    const std::int32_t middle = turn.state->setup.map_width / 2;
    turn.record.own_way = -1;
    turn.record.start.x = middle - 200;
    turn.record.leftmost = middle - 400;
    turn.record.rightmost = middle;
    CHECK_FALSE(turn.judged(rules).has_value());
    // Over the middle and back is over it.
    turn.record.rightmost = middle + 1;
    CHECK(turn.judged(rules) == Breach::OVER_THE_MIDDLE);
    turn.record.start.x = middle + 1;
    CHECK_FALSE(turn.judged(rules).has_value());

    turn.record.own_way = 1;
    turn.record.start.x = middle + 200;
    turn.record.leftmost = middle;
    CHECK_FALSE(turn.judged(rules).has_value());
    turn.record.leftmost = middle - 1;
    CHECK(turn.judged(rules) == Breach::OVER_THE_MIDDLE);
    turn.record.own_way = 0;
    CHECK_FALSE(turn.judged(rules).has_value());
}

TEST_CASE("a grenade at rest before it goes off is a sitter, and its fuse is two to four seconds", "[rules]") {
    const RuleSet rules = rules_of(SchemeRules::BNG);
    Ruled turn;
    turn.record.own_way = 0;
    ShotFired& shot = turn.fired(Weapon::GRENADE);
    shot.fuse_ms = GRENADE_FUSE_MS;
    shot.rested = SITTER_FRAMES - 1;
    CHECK_FALSE(turn.judged(rules).has_value());
    shot.rested = SITTER_FRAMES;
    CHECK(turn.judged(rules) == Breach::SITTER);
    shot.rested = 0;
    for (const std::int32_t seconds : {2, 4}) {
        shot.fuse_ms = seconds * 1000;
        CHECK_FALSE(turn.judged(rules).has_value());
    }

    shot.fuse_ms = 1000;
    CHECK(turn.judged(rules) == Breach::FUSE);
    shot.fuse_ms = 5000;
    CHECK(turn.judged(rules) == Breach::FUSE);
    shot.low_gravity = true;
    CHECK_FALSE(turn.judged(rules).has_value());
    shot.low_gravity = false;
    shot.full_bounce = true;
    CHECK_FALSE(turn.judged(rules).has_value());
}

TEST_CASE("a bazooka is lobbed at a worm, not aimed straight at it", "[rules]") {
    const RuleSet rules = rules_of(SchemeRules::BNG);
    Ruled turn;
    turn.record.own_way = 0;
    ShotFired& shot = turn.fired(Weapon::BAZOOKA);
    shot.from_enemy = 10;
    // 200 pixels level, 15 high at the middle, and then 40.
    shot.flight = {{.x = 0, .y = 0}, {.x = 100, .y = -15}, {.x = 200, .y = 0}};
    CHECK(turn.judged(rules) == Breach::STRAIGHT_BAZOOKA);
    shot.from_enemy = AIMED_AT + 1;
    CHECK_FALSE(turn.judged(rules).has_value());
    shot.from_enemy = 10;
    shot.flight[1].y = -40;
    CHECK_FALSE(turn.judged(rules).has_value());
    // One that went off as it left was aimed at nothing.
    shot.flight = {{.x = 0, .y = 0}};
    CHECK_FALSE(turn.judged(rules).has_value());
}

TEST_CASE("a teleport lands away from the enemy worms", "[rules]") {
    const RuleSet rules = rules_of(SchemeRules::BNG);
    Ruled turn;
    turn.record.own_way = 0;
    turn.fired(Weapon::TELEPORT);
    const Place enemy = enemies(*turn.state, turn.match.turn.team).front();
    turn.record.end = {.x = enemy.x + CLOSE_TELEPORT, .y = enemy.y};
    CHECK(turn.judged(rules) == Breach::CLOSE_TELEPORT);
    turn.record.end = {.x = enemy.x, .y = -5000};
    CHECK_FALSE(turn.judged(rules).has_value());
    // Next to one without a teleport is a walk.
    turn.record.shots.clear();
    turn.record.end = enemy;
    CHECK_FALSE(turn.judged(rules).has_value());
}

TEST_CASE("the crates a rule asks for are found on the map", "[rules]") {
    const Ruled turn;
    CHECK(crates_asked_for(*turn.state, CrateFirst::WEAPON).empty());
    testing::drop_crate(*turn.state, {.x = 300, .y = 0}, CrateKind::WEAPON);
    testing::drop_crate(*turn.state, {.x = 400, .y = 0}, CrateKind::HEALTH);
    testing::drop_crate(*turn.state, {.x = 500, .y = 0}, CrateKind::UTILITY, Weapon::JET_PACK);
    REQUIRE(crates_asked_for(*turn.state, CrateFirst::HEALTH).size() == 1);
    CHECK(crates_asked_for(*turn.state, CrateFirst::HEALTH).front().x == 400);
    CHECK(crates_asked_for(*turn.state, CrateFirst::WEAPON).size() == 2);
}
