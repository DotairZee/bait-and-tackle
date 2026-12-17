// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's PLAN state: running from danger, climbing out of rising
// water, carrying out a plan or searching for one, and the search for a
// high place to teleport to. Then its CARRY_OUT state, which walks to the
// plan's spot, and the states that walk away after firing.
#include <computer/places.hh>
#include <computer/plans.hh>
#include <computer/states.hh>
#include <computer/thinking.hh>
#include <setup/weapon_defaults.hh>
#include <teams/team_records.hh>

#include <wh/sim/state/worm_state.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

using namespace wh::sim;
using wh::sim::testing::empty_mask;
using wh::sim::testing::fill;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t PIXEL = 0x10000;
constexpr std::uint32_t WORM_SHAPE = 3;
constexpr std::uint32_t MULTIPLIER = 0x19660D;
constexpr std::uint32_t INCREMENT = 0x3C6EF35F;
constexpr std::int32_t TELEPORT = 40;
constexpr std::uint32_t WORM_LAYERS = layer_bit(Layer::LANDSCAPE) | layer_bit(Layer::STANDING_WORMS);

std::uint32_t stepped(std::uint32_t seed, std::int32_t steps) {
    for (std::int32_t step = 0; step < steps; ++step) {
        seed = seed * MULTIPLIER + INCREMENT;
    }

    return seed;
}

std::int32_t state_of(ComputerState state) { return static_cast<std::int32_t>(state); }

// A map 600 pixels square with its floor at y 100 and the water at 280:
// team 1's worm (the computer's) standing at x 30, team 2's at x 580, a
// Teleport for team 1, and the computer planning its first worm, its lock
// armed. A pit from x 340 to 360 has its floor at y 228, a hole from 400
// to 460 is open to the water, walled 40 pixels high on both sides, with
// a pillar 4 pixels wide in it up to y 150. The map's right edge is
// walled too.
struct Field {
    TestWorld world;
    Computer computer;
    ObjectId me;
    std::int32_t pauses = 0;

    Field(std::initializer_list<int> worms = {1, 1}) : world(worms), me(world.worm_id(1, 1)) {
        MatchState& match = world.state;
        match.setup.map_width = 600;
        match.setup.map_height = 600;
        match.landscape.mask = empty_mask(600, 600);
        world.solid(0, 100, 340, 600);
        world.solid(340, 228, 360, 600);
        world.solid(360, 100, 400, 600);
        world.solid(428, 150, 432, 600);
        world.solid(460, 100, 600, 600);
        world.solid(396, 60, 400, 100);
        world.solid(460, 60, 464, 100);
        world.solid(596, 0, 600, 100);
        match.world.water.gravity = PIXEL / 8;
        match.data.frame.water_level = 280;
        CollisionShape worm_shape{.hot_x = 5, .hot_y = 5, .mask = empty_mask(10, 10)};
        fill(worm_shape.mask, 0, 0, 10, 10);
        match.setup.shapes[WORM_SHAPE] = worm_shape;
        world.place_worm(1, 1, 30, 99, WORM_LAYERS).state = static_cast<std::int32_t>(WormState::IDLE);
        world.place_worm(2, 1, 580, 99);
        team_record(match, 1).active_worm = 1;
        setup::weapon_defaults::fill_defaults(match.setup.weapons, {.gun_range = 300});
        ammo(Weapon::TELEPORT, 1);
        ComputerBlock& block = computer.block;
        block.team = 1;
        block.skill = 40;
        block.worms_alive = 2;
        block.state = state_of(ComputerState::PLAN);
        block.state_counter = 1;
        block.random = 1;
        block.worm_answer[0] = 1;  // its worm's team and slot
        block.worm_answer[1] = 1;
        block.team_answer[3] = 1;  // the team may choose its weapon
        block.game_answer[4] = 60000;
        block.game_answer[8] = 1;  // the turn's worm
    }

    void ammo(Weapon weapon, std::int32_t count) {
        inventory_of(world.state, 1).counts[wh::ids::weapon_index(weapon)] = count;
    }

    ComputerBlock& block() { return computer.block; }

    // Runs a state's work to its end, each search it calls with it,
    // counting the pauses. After a search the decision goes on from where
    // it stood.
    template <typename Work>
    void drive(Work work) {
        DecideFrame frame{};
        pauses = 0;
        for (;;) {
            Flowed flowed{};
            world.with_delivery([&](MatchDelivery& delivery) {
                flowed = frame.at == 0 ? work(frame, computer, delivery) : step(frame, computer, delivery);
            });
            REQUIRE(flowed.flow != Flow::PAUSE);
            if (flowed.flow == Flow::RETURN) {
                CHECK(flowed.value == 1);
                return;
            }

            bool paused = true;
            while (paused) {
                world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(computer, delivery); });
                pauses += paused ? 1 : 0;
            }
        }
    }

    void plan() { drive(plan_step); }

    void carry_out() { drive(carry_out_step); }

    void walk_away() { drive(walk_away_step); }

    // Where a state's walk leads: the state after the walk, or the state
    // itself when the walk is empty.
    [[nodiscard]] std::int32_t walks_on_to() {
        const ComputerBlock& block = computer.block;
        return block.state == state_of(ComputerState::WALK) ? block.next_state : block.state;
    }

    // Runs the high place search alone: what it gave.
    std::int32_t high_point() {
        computer.run.stack.frames.emplace_back(HighPointFrame{});
        pauses = 0;
        bool paused = true;
        while (paused) {
            world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(computer, delivery); });
            pauses += paused ? 1 : 0;
        }

        return computer.run.stack.returned;
    }

    // What the high place search should find from the computer's random
    // number, worked out place by place: two draws each, across the map's
    // width, the first best of the places that score.
    [[nodiscard]] std::optional<std::pair<std::int32_t, std::int32_t>> expected_high() {
        const MatchState& match = world.state;
        const EntityBlock& at = world.entity(me);
        std::uint32_t random = static_cast<std::uint32_t>(computer.block.random);
        std::optional<std::pair<std::int32_t, std::int32_t>> best;
        std::int32_t best_score = 0;
        for (int tries = 0; tries < 50; ++tries) {
            random = stepped(random, 1);
            const std::int32_t x = static_cast<std::int32_t>((random & 0xFFFFU) % 600U) * PIXEL;
            random = stepped(random, 1);
            std::int32_t y = static_cast<std::int32_t>((random & 0xFFFFU) % 600U) * PIXEL;
            const std::optional<std::int32_t> score =
                high_place_score(match, WORM_LAYERS, at.x.raw(), at.y.raw(), x, y);
            if (score.has_value() && (!best.has_value() || score.value() > best_score)) {
                best = std::pair{x, y};
                best_score = score.value();
            }
        }

        return best;
    }
};

}  // namespace

TEST_CASE("a high place is found by dropping to the ground, away from water, crowds and the worm", "[computer]") {
    Field field;
    const MatchState& match = field.world.state;
    const std::int32_t from_x = 30 * PIXEL;
    const std::int32_t from_y = 99 * PIXEL;

    // Dropped from y 0 to the floor, where the worm's shape stands on it.
    std::int32_t y = 0;
    REQUIRE(high_place_score(match, WORM_LAYERS, from_x, from_y, 320 * PIXEL, y).has_value());
    CHECK(y == 95 * PIXEL);
    CHECK(high_place_score(match, WORM_LAYERS, from_x, from_y, 320 * PIXEL, y) ==
          290 * PIXEL - (95 * PIXEL * 40) + 4 * PIXEL);

    // In the ground, it does not fit.
    y = 150 * PIXEL;
    CHECK_FALSE(high_place_score(match, WORM_LAYERS, from_x, from_y, 320 * PIXEL, y).has_value());

    // Down the hole to 64 pixels above the water, no ground.
    y = 0;
    CHECK_FALSE(high_place_score(match, WORM_LAYERS, from_x, from_y, 410 * PIXEL, y).has_value());

    // The pit's floor is reached by pixels at the lowest it may go.
    y = 0;
    CHECK(drop_to_ground(match, WORM_LAYERS, 350 * PIXEL, y));
    CHECK(y == 216 * PIXEL);

    // The pillar's top has the water near on both sides.
    y = 0;
    CHECK(drop_to_ground(match, WORM_LAYERS, 430 * PIXEL, y));
    CHECK(y == 145 * PIXEL);
    y = 0;
    CHECK_FALSE(high_place_score(match, WORM_LAYERS, from_x, from_y, 430 * PIXEL, y).has_value());

    // A worm within 64 pixels.
    y = 0;
    CHECK_FALSE(high_place_score(match, WORM_LAYERS, from_x, from_y, 570 * PIXEL, y).has_value());

    // Nothing in the world to crowd it.
    Field empty;
    for (const ObjectId id : std::vector<ObjectId>(empty.world.state.world.entities.slots().begin(),
                                                   empty.world.state.world.entities.slots().end())) {
        empty.world.state.world.entities.empty_slot(id);
    }

    y = 0;
    CHECK(high_place_score(empty.world.state, WORM_LAYERS, from_x, from_y, 570 * PIXEL, y).has_value());

    // Within 256 pixels of the worm, across and up added.
    y = 0;
    CHECK_FALSE(high_place_score(match, WORM_LAYERS, 320 * PIXEL, 0, 325 * PIXEL, y).has_value());
}

TEST_CASE("the high place search tries 50 random places and keeps the best", "[computer]") {
    Field field;
    const std::optional<std::pair<std::int32_t, std::int32_t>> best = field.expected_high();
    REQUIRE(best.has_value());
    CHECK(field.high_point() == 1);
    CHECK(field.pauses == 50);
    CHECK(field.computer.run.high_x == best.value().first);
    CHECK(field.computer.run.high_y == best.value().second);
    CHECK(static_cast<std::uint32_t>(field.block().random) == stepped(1, 100));

    // Its own weapon the Teleport, the same.
    Field own;
    own.block().worm_answer[15] = TELEPORT;
    CHECK(own.high_point() == 1);
    CHECK(own.computer.run.high_x == best.value().first);

    // Nowhere to go: the water risen to the floor.
    Field flooded;
    flooded.world.state.data.frame.water_level = 100;
    CHECK(flooded.high_point() == 0);
    CHECK(flooded.pauses == 50);
}

TEST_CASE("the high place search needs the Teleport and no other weapon of the worm's own", "[computer]") {
    Field field;
    field.block().worm_answer[15] = 1;
    CHECK(field.high_point() == 0);
    CHECK(field.pauses == 0);
    field.block().worm_answer[15] = 0;
    field.ammo(Weapon::TELEPORT, 0);
    CHECK(field.high_point() == 0);
    CHECK(field.pauses == 0);
    CHECK(field.block().random == 1);
}

TEST_CASE("with danger about, the computer walks to its best spot and starts again", "[computer]") {
    Field field;
    field.world.state.data.teams.teams[1].worms[0].health = 0;
    field.plan();
    const ComputerBlock& block = field.block();
    CHECK(block.spot_count > 0);
    CHECK(block.state == state_of(ComputerState::WALK));
    CHECK(block.next_state == state_of(ComputerState::START));
    CHECK(field.pauses > 0);
}

TEST_CASE("with danger about and nowhere to go, the computer plans for its new worm", "[computer]") {
    Field field;
    field.world.state.data.teams.teams[1].worms[0].health = 0;
    field.world.entity(field.me).state = 0;
    field.plan();
    const ComputerBlock& block = field.block();
    CHECK(block.spot_count == 0);
    CHECK(block.planning_worm == 1);
    CHECK(block.route_worm == 1);
    CHECK(block.state == state_of(ComputerState::NEXT_WORM));
    CHECK(block.next_state == state_of(ComputerState::PLAN));
}

TEST_CASE("in sudden death with the water near, the computer teleports to a higher place", "[computer]") {
    Field field;
    field.world.state.settings.water_rise_per_turn = 50;
    field.block().game_answer[3] = 1;
    const std::optional<std::pair<std::int32_t, std::int32_t>> best = field.expected_high();
    REQUIRE(best.has_value());
    field.plan();
    const ComputerBlock& block = field.block();
    CHECK(field.pauses == 50);
    CHECK(block.target_x == best.value().first >> 16);
    CHECK(block.target_y == best.value().second >> 16);
    CHECK(block.plan[PLAN_WEAPON] == TELEPORT);
    CHECK(block.target_word == 1);
    CHECK(block.state == state_of(ComputerState::TARGET));
    CHECK(block.state_counter == 0);
    CHECK(block.wait_frames == 10);

    // Before logic version 0x103, the target's third word is 0 under the
    // team state rule's first value, else it is kept.
    for (const std::uint8_t rule : {std::uint8_t{0}, std::uint8_t{1}}) {
        Field old;
        old.world.state.settings.water_rise_per_turn = 50;
        old.world.state.settings.logic_version = 0x102;
        old.world.state.setup.team_state_rule = rule;
        old.block().game_answer[3] = 1;
        old.block().target_word = 5;
        old.plan();
        CHECK(old.block().state == state_of(ComputerState::TARGET));
        CHECK(old.block().target_word == (rule == 0 ? 0 : 5));
    }
}

TEST_CASE("the computer climbs only to a higher place, and then arms its worm's lock", "[computer]") {
    // Its worm higher than anywhere it could go.
    Field high;
    high.world.state.settings.water_rise_per_turn = 50;
    high.block().game_answer[3] = 1;
    high.block().state_counter = 0;
    high.world.entity(high.me).y = wh::math::Fixed::from_int(40);
    high.plan();
    CHECK(high.pauses == 50);
    CHECK(high.block().state == state_of(ComputerState::PLAN));
    CHECK(high.block().state_counter == 1);
    CHECK(high.block().wait_frames == 50);

    // No Teleport.
    Field none;
    none.world.state.settings.water_rise_per_turn = 50;
    none.block().game_answer[3] = 1;
    none.block().state_counter = 0;
    none.ammo(Weapon::TELEPORT, 0);
    none.plan();
    CHECK(none.pauses == 0);
    CHECK(none.block().state_counter == 1);
}

TEST_CASE("the computer does not climb outside sudden death, far from the water or with no weapon choice",
          "[computer]") {
    const auto unclimbed = [](Field& field) {
        field.block().state_counter = 0;
        field.plan();
        CHECK(field.pauses == 0);
        CHECK(field.block().state_counter == 1);
    };

    Field calm;
    calm.world.state.settings.water_rise_per_turn = 50;
    unclimbed(calm);
    Field far;
    far.world.state.settings.water_rise_per_turn = 10;
    far.block().game_answer[3] = 1;
    unclimbed(far);
    Field taken;
    taken.world.state.settings.water_rise_per_turn = 50;
    taken.block().game_answer[3] = 1;
    taken.block().team_answer[5] = 1;
    unclimbed(taken);
    Field closed;
    closed.world.state.settings.water_rise_per_turn = 50;
    closed.block().game_answer[3] = 1;
    closed.block().team_answer[3] = 0;
    unclimbed(closed);
}

TEST_CASE("for the same worm with a plan, the computer carries it out", "[computer]") {
    for (const std::int32_t damage : {0, 5}) {
        for (const std::int32_t open : {1, 0}) {
            Field field;
            ComputerBlock& block = field.block();
            block.planning_worm = 1;
            block.plan[PLAN_KIND] = 2;
            block.plan[PLAN_ENEMY_DAMAGE] = damage;
            block.team_answer[3] = open;
            field.plan();
            CHECK(block.state == state_of(ComputerState::CARRY_OUT));
            CHECK(block.wait_frames == 10);
            // A plan that hurts no enemy draws a number, while the team may
            // choose.
            const bool draws = damage == 0 && open != 0;
            CHECK(static_cast<std::uint32_t>(block.random) == stepped(1, draws ? 1 : 0));
        }
    }
}

TEST_CASE("for the same worm with no plan, the computer teleports on a draw or walks and gives up", "[computer]") {
    // Seeds whose draw after the high place search's 100 has its bit set,
    // and clear.
    std::uint32_t set = 1;
    while ((stepped(set, 101) & 0x10000U) == 0) {
        ++set;
    }

    std::uint32_t clear = 1;
    while ((stepped(clear, 101) & 0x10000U) != 0) {
        ++clear;
    }

    Field teleports;
    teleports.block().planning_worm = 1;
    teleports.block().random = set;
    const std::optional<std::pair<std::int32_t, std::int32_t>> best = teleports.expected_high();
    REQUIRE(best.has_value());
    const std::uint32_t match_random = teleports.world.state.data.random.match_random;
    teleports.plan();
    CHECK(teleports.world.state.data.random.match_random != match_random);
    CHECK(teleports.block().state == state_of(ComputerState::TARGET));
    CHECK(teleports.block().target_x == best.value().first >> 16);

    Field walks;
    walks.block().planning_worm = 1;
    walks.block().random = clear;
    walks.plan();
    CHECK(walks.block().state == state_of(ComputerState::WALK));
    CHECK(walks.block().next_state == state_of(ComputerState::GIVE_UP));

    // No high place: it walks.
    Field grounded;
    grounded.block().planning_worm = 1;
    grounded.ammo(Weapon::TELEPORT, 0);
    grounded.plan();
    CHECK(grounded.block().state == state_of(ComputerState::WALK));
    CHECK(grounded.block().next_state == state_of(ComputerState::GIVE_UP));

    // No weapon choice: no high place search, and nowhere to go.
    Field stuck;
    stuck.block().planning_worm = 1;
    stuck.block().team_answer[3] = 0;
    stuck.world.entity(stuck.me).state = 0;
    stuck.plan();
    CHECK(stuck.block().state == state_of(ComputerState::GIVE_UP));
    CHECK(stuck.block().random == 1);
}

TEST_CASE("the computer's last worm backflips when another stands on it, five times at most", "[computer]") {
    Field field({1, 4});
    ComputerBlock& block = field.block();
    block.planning_worm = 1;
    block.worms_alive = 1;
    block.team_answer[3] = 0;
    // An empty slot, and worms too far across, too high above, and level.
    const ObjectId gone = field.world.add_stone(30, 90);
    field.world.state.world.entities.empty_slot(gone);
    field.world.place_worm(2, 1, 41, 90);
    field.world.place_worm(2, 2, 30, 81);
    field.world.place_worm(2, 3, 25, 99);
    field.world.place_worm(2, 4, 400, 99);
    const std::uint32_t match_random = field.world.state.data.random.match_random;
    field.plan();
    CHECK(block.state != state_of(ComputerState::WAIT_STILL));
    CHECK(block.restarts == 0);
    // Its last worm draws nothing from the match.
    CHECK(field.world.state.data.random.match_random == match_random);

    // One on it.
    field.world.place_worm(2, 4, 35, 83);
    block.state = state_of(ComputerState::PLAN);
    block.state_counter = 1;
    field.plan();
    CHECK(block.state == state_of(ComputerState::WAIT_STILL));
    CHECK(block.next_state == state_of(ComputerState::START));
    CHECK(block.command == 101);
    CHECK(block.restarts == 1);

    block.restarts = 5;
    block.state = state_of(ComputerState::PLAN);
    block.state_counter = 1;
    field.plan();
    CHECK(block.state != state_of(ComputerState::WAIT_STILL));
    CHECK(block.restarts == 5);
}

TEST_CASE("for a new worm, the computer waits for the world to settle", "[computer]") {
    Field field;
    field.block().planning_worm = 2;
    field.world.state.data.frame.physics_countdown = 3;
    field.plan();
    CHECK(field.block().route_worm == 1);
    CHECK(field.block().planning_worm == 2);
    CHECK(field.block().state == state_of(ComputerState::PLAN));
    CHECK(field.pauses == 0);
}

TEST_CASE("for a new worm, the computer picks up a crate within reach", "[computer]") {
    // A crate where its worm stands: no walk, so it backflips.
    Field here;
    here.world.add_stone(30, 99, layer_bit(Layer::LANDSCAPE), Layer::CRATES);
    here.plan();
    CHECK(here.block().state == state_of(ComputerState::WAIT_STILL));
    CHECK(here.block().command == 101);

    Field there;
    there.world.add_stone(200, 99, layer_bit(Layer::LANDSCAPE), Layer::CRATES);
    there.plan();
    CHECK(there.block().state == state_of(ComputerState::WALK));
    CHECK(there.block().next_state == state_of(ComputerState::START));
}

TEST_CASE("for a new worm, the computer searches for a shot and carries it out or moves on", "[computer]") {
    // No weapon choice.
    Field closed;
    closed.block().team_answer[3] = 0;
    closed.plan();
    CHECK(closed.block().state == state_of(ComputerState::NEXT_WORM));
    CHECK(closed.block().next_state == state_of(ComputerState::PLAN));

    // Nothing to shoot with.
    Field unarmed;
    unarmed.plan();
    CHECK(unarmed.block().plan[PLAN_KIND] == 0);
    CHECK(unarmed.block().state == state_of(ComputerState::NEXT_WORM));

    // A plan, carried out by a careless computer or with little time left,
    // else after the next worm.
    for (const std::int32_t skill : {40, 60}) {
        for (const std::int32_t time : {60000, 10000}) {
            Field field;
            // Its own weapon, Dynamite, tried alone, with the enemy beside it.
            field.world.place_worm(2, 1, 40, 99);
            field.ammo(Weapon::DYNAMITE, 1);
            field.block().worm_answer[15] = 21;
            field.block().skill = skill;
            field.block().game_answer[4] = time;
            field.plan();
            CHECK(field.block().plan[PLAN_KIND] != 0);
            const bool now = skill < 50 || time < 20000;
            CHECK(field.block().state == state_of(now ? ComputerState::CARRY_OUT : ComputerState::NEXT_WORM));
        }
    }
}

TEST_CASE("the computer carries out a plan made for another worm by selecting that worm first", "[computer]") {
    Field field;
    ComputerBlock& block = field.block();
    block.state = state_of(ComputerState::CARRY_OUT);
    block.plan[PLAN_WORM] = 2;
    block.plan[PLAN_KIND] = 1;
    field.carry_out();
    CHECK(block.state == state_of(ComputerState::NEXT_WORM));
    CHECK(block.next_state == state_of(ComputerState::CARRY_OUT));
    CHECK(block.wait_frames == 10);
    CHECK(block.state_counter == 0);
}

TEST_CASE("the computer walks to its plan's spot and on to the state that fires its kind of weapon", "[computer]") {
    struct Kind {
        PlanKind kind;
        std::size_t spot_word;
        ComputerState then;
    };

    for (const Kind kind : {Kind{PlanKind::PLACED, PLACED_SPOT, ComputerState::PLACE_WEAPON},
                            Kind{PlanKind::LINE, LINE_SPOT, ComputerState::AIM_LINE},
                            Kind{PlanKind::THROWN, THROW_SPOT, ComputerState::PREPARE_SHOT},
                            Kind{PlanKind::TARGETED, TARGETED_SPOT, ComputerState::AIM_STRIKE},
                            Kind{PlanKind::CLOSE, CLOSE_SPOT, ComputerState::CLOSE_BLOW}}) {
        Field field;
        ComputerBlock& block = field.block();
        block.state = state_of(ComputerState::CARRY_OUT);
        block.plan[PLAN_WORM] = 1;
        block.route_worm = 1;
        block.plan[PLAN_KIND] = static_cast<std::int32_t>(kind.kind);
        block.plan[kind.spot_word] = 1;
        block.spots[1] = ComputerSpot{.x = 30, .y = 99, .walk = 0};
        field.carry_out();
        CHECK(block.state == state_of(kind.then));
        CHECK(block.state_counter == 0);
    }

    // With no plan it starts again.
    Field field;
    ComputerBlock& block = field.block();
    block.state = state_of(ComputerState::CARRY_OUT);
    block.plan[PLAN_WORM] = 1;
    block.route_worm = 1;
    field.carry_out();
    CHECK(block.state == state_of(ComputerState::START));
    CHECK(block.wait_frames == 10);
}

TEST_CASE("back at its plan's worm, the computer arms the lock, then finds its spots and plans again", "[computer]") {
    Field field;
    field.world.place_worm(2, 1, 40, 99);
    field.ammo(Weapon::DYNAMITE, 1);
    ComputerBlock& block = field.block();
    block.worm_answer[15] = 21;
    block.game_answer[4] = 10000;
    field.plan();
    REQUIRE(block.state == state_of(ComputerState::CARRY_OUT));
    REQUIRE(block.plan[PLAN_KIND] == static_cast<std::int32_t>(PlanKind::PLACED));
    const ComputerPlan made = block.plan;

    // Planning for another worm in between moved its spots on.
    block.route_worm = 2;
    block.state_counter = 0;
    block.random = 7;
    block.spot_count = 0;
    field.carry_out();
    CHECK(block.state == state_of(ComputerState::CARRY_OUT));
    CHECK(block.state_counter == 1);
    CHECK(block.wait_frames == 50);
    CHECK(block.route_worm == 2);

    // Its spots found again and the search run again from the plan's
    // generator, it makes the same plan and walks to set it down.
    field.carry_out();
    CHECK(block.route_worm == 1);
    CHECK(block.spot_count > 0);
    CHECK(block.plan == made);
    CHECK(field.walks_on_to() == state_of(ComputerState::PLACE_WEAPON));
    CHECK(field.pauses > 0);
}

TEST_CASE("back at its plan's worm, the computer gives up with nowhere to go and starts again with no plan",
          "[computer]") {
    // Nowhere to go: the worm is not standing.
    Field stuck;
    ComputerBlock& block = stuck.block();
    block.state = state_of(ComputerState::CARRY_OUT);
    block.plan[PLAN_WORM] = 1;
    block.plan[PLAN_KIND] = 1;
    block.route_worm = 2;
    stuck.world.entity(stuck.me).state = 0;
    stuck.carry_out();
    CHECK(block.route_worm == 1);
    CHECK(block.state == state_of(ComputerState::NEXT_WORM));
    CHECK(block.next_state == state_of(ComputerState::GIVE_UP));
    CHECK(block.plan[PLAN_KIND] == 1);

    // No shot found again: it starts again, the generator the plan's.
    Field unarmed;
    ComputerBlock& again = unarmed.block();
    again.state = state_of(ComputerState::CARRY_OUT);
    again.plan[PLAN_WORM] = 1;
    again.plan[PLAN_KIND] = 1;
    again.plan[PLAN_RANDOM] = 3;
    again.route_worm = 2;
    again.team_answer[3] = 0;
    unarmed.carry_out();
    CHECK(again.route_worm == 1);
    CHECK(again.plan[PLAN_KIND] == 0);
    CHECK(again.random == 3);
    CHECK(again.state == state_of(ComputerState::START));
}

TEST_CASE("after firing, the computer walks to the best place away from where its shot landed", "[computer]") {
    struct Fired {
        ComputerState state;
        std::size_t x_word;
        std::size_t y_word;
    };

    for (const Fired fired : {Fired{ComputerState::SHOT, THROW_HIT_X, THROW_HIT_Y},
                              Fired{ComputerState::LINE_FIRED, LINE_HIT_X, LINE_HIT_Y},
                              Fired{ComputerState::STRIKE_FIRED, TARGETED_HIT_X, TARGETED_HIT_Y},
                              Fired{ComputerState::CLOSE_STRUCK, CLOSE_X, CLOSE_Y}}) {
        Field field;
        ComputerBlock& block = field.block();
        block.state = state_of(fired.state);
        block.team_answer[3] = 0;
        block.plan[fired.x_word] = 200 * PIXEL;
        block.plan[fired.y_word] = 99 * PIXEL;
        field.walk_away();
        CHECK(block.route_count > 0);
        CHECK(field.pauses > 0);
        CHECK(field.walks_on_to() == state_of(ComputerState::START));
    }
}

TEST_CASE("after firing, the computer waits for its worm, and may shoot again after a straight shot", "[computer]") {
    // A worm that cannot act yet: nothing changes.
    Field busy;
    busy.block().state = state_of(ComputerState::SHOT);
    busy.world.entity(busy.me).state = static_cast<std::int32_t>(WormState::CHARGING);
    busy.walk_away();
    CHECK(busy.block().state == state_of(ComputerState::SHOT));
    CHECK(busy.block().wait_frames == 0);

    // Its team may still choose a weapon: it starts again at once.
    Field again;
    again.block().state = state_of(ComputerState::LINE_FIRED);
    again.walk_away();
    CHECK(again.block().state == state_of(ComputerState::START));
    CHECK(again.block().route_count == 0);
    CHECK(again.pauses == 0);
}

TEST_CASE("after firing, the computer starts again when no place to walk to is found or kept", "[computer]") {
    // A walking worm may act, but no places are searched from a walk.
    Field walking;
    walking.block().state = state_of(ComputerState::STRIKE_FIRED);
    walking.world.entity(walking.me).state = static_cast<std::int32_t>(WormState::WALKING);
    walking.walk_away();
    CHECK(walking.block().route_count == 0);
    CHECK(walking.block().state == state_of(ComputerState::START));

    // Against the wall on its right, every place it can reach is on the
    // near side of a shot that landed a quarter pixel to its left.
    Field cornered;
    EntityBlock& worm = cornered.world.entity(cornered.me);
    worm.x = wh::math::Fixed::from_raw(395 * PIXEL + PIXEL / 2);
    ComputerBlock& block = cornered.block();
    block.state = state_of(ComputerState::SHOT);
    block.plan[THROW_HIT_X] = 395 * PIXEL + PIXEL / 4;
    block.plan[THROW_HIT_Y] = 99 * PIXEL;
    cornered.walk_away();
    CHECK(block.route_count > 0);
    CHECK(block.state == state_of(ComputerState::START));
    CHECK(block.wait_frames == 10);
}
