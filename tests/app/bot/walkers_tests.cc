// SPDX-License-Identifier: GPL-3.0-or-later
// The team's walkers on the run: what setting them off now is worth, and the
// hands that watch them and press the fire key as it is worth the most.
#include <bot_match.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/position.hh>
#include <wh/bot/walkers.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/match.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

using namespace wh::bot;

namespace {

constexpr std::int32_t SHEEP_BLAST = 75;
constexpr std::int32_t FAR = 1000;  // past any blast's reach
constexpr std::int32_t OFF_MAP = 10'000;
constexpr std::int32_t HEALTH = 100;

// A copy of the test match's first turn with a sheep of the turn's team on
// the run, the worms all far from one another in the air, off the map's side.
struct Field {
    Field() : state(std::make_unique<wh::sim::MatchState>(match.live->state())) {
        std::int32_t column = 0;
        for (auto& node : state->objects) {
            if (auto* const worm = std::get_if<wh::sim::Worm>(&node.kind)) {
                put(worm->entity, {.x = OFF_MAP + (FAR * ++column), .y = 0});
            }
        }

        wh::sim::Projectile shot{};
        shot.block.launch.team = static_cast<std::int32_t>(match.turn.team);
        shot.block.shot.flight = wh::sim::Flight::WALKING;
        shot.block.shot.detonation = wh::sim::Detonation::EXPLODES;
        shot.block.shot.explosion_size = SHEEP_BLAST;
        sheep_id = state->objects.add(state->objects.root(), shot);
        for (wh::sim::TeamRecord& team : state->data.teams.teams) {
            for (wh::sim::WormRecord& worm : team.worms) {
                worm.health = worm.health > 0 ? HEALTH : worm.health;
            }
        }

        // No water for a worm to fall in, but where a test lets it in.
        state->data.frame.water_level = FAR * FAR;
    }

    static void put(wh::sim::EntityBase& entity, Place at) {
        entity.block.x = wh::math::Fixed::from_int(at.x);
        entity.block.y = wh::math::Fixed::from_int(at.y);
    }

    [[nodiscard]] wh::sim::Projectile& sheep() const { return state->objects.get<wh::sim::Projectile>(sheep_id); }

    [[nodiscard]] Place enemy() const { return enemies(*state, match.turn.team).front(); }

    // The sheep `across` pixels to the left of the first enemy worm.
    void beside_enemy(std::int32_t across) const { put(sheep().entity, {.x = enemy().x - across, .y = enemy().y}); }

    // What the sheep would do set off now, which it can be.
    [[nodiscard]] SetOff look() const {
        const std::optional<SetOff> now = set_off_now(*state, match.turn.team);
        REQUIRE(now.has_value());
        return now.value_or(SetOff{});
    }

    [[nodiscard]] std::int64_t worth() const { return look().value; }

    testing::BotMatch match;
    std::unique_ptr<wh::sim::MatchState> state;
    wh::sim::ObjectId sheep_id{};
};

// Whether the fire key is down after each of the frames the hands of `plan`
// watch the sheep at each of `places`, so far from the enemy worm.
std::vector<bool> watched_at(const Field& field, const Plan& plan, const std::vector<std::int32_t>& places) {
    const Moment moment = field.match.moment();
    wh::controls::MatchInput input = moment.input;
    wh::controls::Devices devices = moment.devices;
    Hands hands(plan, field.match.turn);
    // The watch begins.
    field.beside_enemy(FAR / 2);
    hands.act(*field.state, input, devices);
    std::vector<bool> down;
    for (const std::int32_t place : places) {
        field.beside_enemy(place);
        hands.act(*field.state, input, devices);
        down.push_back(devices.down(Key::SPACE));
    }

    return down;
}

}  // namespace

TEST_CASE("a walker beside an enemy worm is worth its blast's harm there, and less the farther it is", "[walkers]") {
    const Field field;
    field.beside_enemy(FAR / 2);
    CHECK(field.worth() == 0);
    field.beside_enemy(0);
    CHECK(field.worth() == ENEMY_POINT * SHEEP_BLAST);
    field.beside_enemy(60);
    CHECK(field.worth() < ENEMY_POINT * SHEEP_BLAST);
    CHECK(field.worth() > 0);
    // A fuse's end is not the fire key's, nor another team's sheep its own.
    field.sheep().block.shot.detonation = wh::sim::Detonation::NONE;
    CHECK_FALSE(set_off_now(*field.state, field.match.turn.team).has_value());
    field.sheep().block.shot.detonation = wh::sim::Detonation::EXPLODES;
    CHECK_FALSE(set_off_now(*field.state, field.match.turn.team + 1).has_value());
    field.sheep().entity.block.drowned = 1;
    CHECK_FALSE(set_off_now(*field.state, field.match.turn.team).has_value());
}

TEST_CASE("a walker beside a worm of its own side costs, a worm killed the most", "[walkers]") {
    const Field field;
    const wh::sim::Worm* const own = worm_of(*field.state, field.match.turn.team, field.match.turn.worm);
    REQUIRE(own != nullptr);
    Field::put(field.sheep().entity, place_of(*own));
    CHECK(field.worth() == -OWN_POINT * SHEEP_BLAST);
    field.state->data.teams.teams.at(field.match.turn.team - 1).worms.at(field.match.turn.worm - 1).health = 10;
    CHECK(field.worth() == -((OWN_POINT * 10) + OWN_KILLED));
}

TEST_CASE("a worm the blast throws into the water is worth all its health and its death", "[walkers]") {
    const Field field;
    field.beside_enemy(40);
    const std::int64_t hurt = field.worth();
    field.state->data.frame.water_level = 200;
    CHECK(field.worth() == (ENEMY_POINT * HEALTH) + ENEMY_KILLED);
    CHECK(field.worth() > hurt);
    // One too high above it to have come down by the time the eye gives up.
    field.state->data.frame.water_level = FAR * FAR;
    CHECK(field.worth() == hurt);
}

TEST_CASE("the hands set a watched walker off once what it is worth falls, not before", "[walkers][hands]") {
    const Field field;
    const Plan plan{.steps = {watch(300)}, .words = "watch"};
    CHECK(watched_at(field, plan, {100, 60, 20, 5, 40, 80}) ==
          std::vector<bool>{false, false, false, false, true, false});
    // One that never comes near enough is let run on.
    CHECK(watched_at(field, plan, {140, 120, 130, 140, 150}) == std::vector<bool>(5, false));
    // Late hands press as many frames later.
    CHECK(watched_at(field, {.steps = {{.what = Do::WATCH, .a = 300, .b = 2}}, .words = "late"},
                     {20, 5, 40, 40, 40, 40}) == std::vector<bool>{false, false, false, false, true, false});
}

TEST_CASE("a watch goes on beside the plan's other steps and after them", "[walkers][hands]") {
    const Field field;
    const Moment moment = field.match.moment();
    wh::controls::MatchInput input = moment.input;
    wh::controls::Devices devices = moment.devices;
    Hands hands({.steps = {watch(300), hold(Key::LEFT, 2)}, .words = "watch"}, field.match.turn);
    field.beside_enemy(5);
    hands.act(*field.state, input, devices);
    hands.act(*field.state, input, devices);
    field.beside_enemy(60);
    hands.act(*field.state, input, devices);
    CHECK(devices.down(Key::LEFT));
    CHECK(devices.down(Key::SPACE));
    CHECK_FALSE(hands.idle());
    for (std::int32_t frame = 0; frame < 10; ++frame) {
        hands.act(*field.state, input, devices);
    }

    // The walker stays where it was set off from, worth no less than then.
    CHECK_FALSE(devices.down(Key::LEFT));
    CHECK_FALSE(devices.down(Key::SPACE));
    CHECK(hands.idle());
    CHECK(devices.presses(Key::SPACE) == 1);
}

TEST_CASE("the less a watched walker has left to run the less is enough", "[walkers][hands]") {
    const Field field;
    const Plan plan{.steps = {watch(600)}, .words = "watch"};
    std::vector<std::int32_t> places{60, 100};
    CHECK(watched_at(field, plan, places) == std::vector<bool>{false, false});
    places.insert(places.begin(), 500, FAR / 2);
    CHECK(watched_at(field, plan, places).back());
}

TEST_CASE("the Sheep on a Rope is pressed until its ropes are used up", "[walkers][hands]") {
    const Field field;
    field.sheep().block.shot.detonation = wh::sim::Detonation::ACTS;
    CHECK(field.look().roped);
    CHECK(watched_at(field, {.steps = {watch(300)}, .words = "watch"}, {5, 60, 60, 60, 60, 60}) ==
          std::vector<bool>{false, true, false, true, false, true});
    field.sheep().block.shot.flight = wh::sim::Flight::ROPE_SHEEP;
    CHECK(field.look().roped);
}

TEST_CASE("the walkers the fire key sets off are watched, and nothing else", "[walkers]") {
    CHECK(set_off_running(Weapon::SHEEP));
    CHECK(set_off_running(Weapon::SHEEP_ON_A_ROPE));
    CHECK_FALSE(set_off_running(Weapon::DYNAMITE));
    CHECK_FALSE(set_off_running(Weapon::MOLE_BOMB));
}
