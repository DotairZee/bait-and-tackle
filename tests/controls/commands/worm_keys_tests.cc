// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/controls/profile/default_bindings.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <support/input_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <utility>
#include <vector>

using namespace wh::controls;
using wh::controls::testing::InputMatch;
namespace sim = wh::sim;
using Ids = std::vector<sim::MessageId>;

namespace {

// A team at its turn with a weapon in hand.
InputMatch turn_with_weapon() {
    InputMatch match;
    match.start_turn();
    match.team(1).block.weapon = sim::Weapon::BAZOOKA;
    return match;
}

}  // namespace

TEST_CASE("the position lock arms from logic version -1") {
    InputMatch match = turn_with_weapon();
    match.key(Key::T, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::ARM_POSITION_LOCK});
    match.state.settings.logic_version = -2;
    match.key(Key::T, false);
    match.key(Key::T, true);
    CHECK(match.produce().empty());
}

TEST_CASE("the worm select key picks the next worm while the worm may still be chosen") {
    InputMatch match = turn_with_weapon();
    match.key(Key::TAB, true);
    CHECK(match.produce().empty());
    match.state.data.frame.worm_select = 1;
    match.key(Key::TAB, false);
    // Only a press picks one.
    CHECK(match.produce().empty());
    match.key(Key::TAB, true);
    const std::vector<sim::Command> commands = match.produce();
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].id == sim::MessageId::NEXT_WORM);
    CHECK(testing::words(commands[0]) == std::vector<std::int32_t>{1});
    match.record().turn_running = 1;
    match.key(Key::TAB, false);
    match.key(Key::TAB, true);
    CHECK(match.produce().empty());
}

TEST_CASE("a team aiming with the cursor reads no movement keys, and before logic version 483 no worm select") {
    InputMatch match = turn_with_weapon();
    match.state.data.frame.worm_select = 1;
    match.input.team(1).aims_with_cursor = true;
    match.key(Key::LEFT, true);
    match.key(Key::TAB, true);
    match.key(Key::T, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::ARM_POSITION_LOCK, sim::MessageId::NEXT_WORM});
    match.state.settings.logic_version = 482;
    match.key(Key::TAB, false);
    match.key(Key::TAB, true);
    match.key(Key::T, false);
    match.key(Key::T, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::ARM_POSITION_LOCK});
}

TEST_CASE("the movement keys, held, each make their command every step") {
    InputMatch match = turn_with_weapon();
    match.key(Key::UP, true);
    match.key(Key::DOWN, true);
    match.key(Key::LEFT, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::AIM_UP, sim::MessageId::AIM_DOWN, sim::MessageId::WALK_LEFT});
    CHECK(match.produce_ids() == Ids{sim::MessageId::AIM_UP, sim::MessageId::AIM_DOWN, sim::MessageId::WALK_LEFT});
    match.key(Key::LEFT, false);
    match.key(Key::RIGHT, true);
    match.key(Key::UP, false);
    match.key(Key::DOWN, false);
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_RIGHT});
}

TEST_CASE("Shift with a movement locks the facing from logic version 29") {
    InputMatch match = turn_with_weapon();
    match.key(Key::LEFT_SHIFT, true);
    CHECK(match.produce().empty());
    match.key(Key::LEFT, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT, sim::MessageId::LOCK_FACING});
    match.state.settings.logic_version = 28;
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
}

TEST_CASE("aiming while walking holds the walk under the scheme's walk pause") {
    InputMatch match = turn_with_weapon();
    match.state.settings.walk_pause = 1;
    match.set_state(sim::WormState::WALKING);
    match.key(Key::LEFT, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
    // The first step of Up defers the walk, and the aim with it.
    match.key(Key::UP, true);
    CHECK(match.produce().empty());
    CHECK(match.input.team(1).aim_hold == AimHold::HOLDING);
    // Then the walk goes on and the aim waits.
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
    // Letting go of the aim lets it go.
    match.key(Key::UP, false);
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
    CHECK(match.input.team(1).aim_hold == AimHold::NONE);
    // Aim and walk keys both, standing: nothing changes the hold.
    match.set_state(sim::WormState::IDLE);
    match.key(Key::UP, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::AIM_UP, sim::MessageId::WALK_LEFT});
}

TEST_CASE("the aim hold lets go in other states, without the scheme's pause, and when no single walk key is held") {
    InputMatch match = turn_with_weapon();
    match.set_state(sim::WormState::WALKING);
    match.key(Key::LEFT, true);
    match.key(Key::UP, true);
    SECTION("no walk pause") {
        match.input.team(1).aim_hold = AimHold::HOLDING;
        CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
        CHECK(match.input.team(1).aim_hold == AimHold::HOLDING);
    }

    SECTION("the jet pack") {
        match.input.team(1).aim_hold = AimHold::HOLDING;
        match.set_state(sim::WormState::JET_PACK);
        CHECK(match.produce_ids() == Ids{sim::MessageId::AIM_UP, sim::MessageId::WALK_LEFT});
    }

    SECTION("both walk keys") {
        match.state.settings.walk_pause = 1;
        match.key(Key::RIGHT, true);
        CHECK(match.produce_ids() ==
              Ids{sim::MessageId::AIM_UP, sim::MessageId::WALK_LEFT, sim::MessageId::WALK_RIGHT});
    }

    SECTION("Down, and the aim-hold key") {
        match.state.settings.walk_pause = 1;
        match.key(Key::UP, false);
        match.key(Key::DOWN, true);
        CHECK(match.produce().empty());
        CHECK(match.input.team(1).aim_hold == AimHold::HOLDING);
    }

    SECTION("an idle worm keeps the hold") {
        match.input.team(1).aim_hold = AimHold::HOLDING;
        match.set_state(sim::WormState::IDLE_BLOCKED);
        CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
        match.set_state(sim::WormState::AIMING);
        CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_LEFT});
    }
}

TEST_CASE("the fire key fires a weapon in hand once a press, and its release follows a charge") {
    InputMatch match = turn_with_weapon();
    match.key(Key::SPACE, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::FIRE});
    CHECK(match.input.team(1).fire_held);
    CHECK(match.produce().empty());
    match.set_state(sim::WormState::CHARGING);
    match.record().turn_running = 1;
    match.key(Key::SPACE, false);
    CHECK(match.produce_ids() == Ids{sim::MessageId::FIRE_RELEASED});
    CHECK_FALSE(match.input.team(1).fire_held);
}

TEST_CASE("a fire key let go of outside a charge just lets go") {
    InputMatch match = turn_with_weapon();
    match.key(Key::SPACE, true);
    static_cast<void>(match.produce());
    SECTION("not charging") {}
    SECTION("charging before the turn runs") { match.set_state(sim::WormState::CHARGING); }
    match.key(Key::SPACE, false);
    CHECK(match.produce().empty());
    CHECK_FALSE(match.input.team(1).fire_held);
}

TEST_CASE("the fire latch lets go when the keys swap") {
    InputMatch match = turn_with_weapon();
    match.key(Key::SPACE, true);
    static_cast<void>(match.produce());
    match.set_state(sim::WormState::NINJA_ROPE);
    // Space is the jump now.
    CHECK(match.produce().empty());
    CHECK_FALSE(match.input.team(1).fire_held);
}

TEST_CASE("without a weapon only a flung worm fires") {
    InputMatch match;
    match.start_turn();
    match.key(Key::SPACE, true);
    CHECK(match.produce().empty());
    match.set_state(sim::WormState::KNOCKED);
    match.key(Key::SPACE, false);
    match.key(Key::SPACE, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::FIRE});
}

TEST_CASE("Backspace backflips and Return jumps; on the rope Return fires and Space jumps") {
    InputMatch match = turn_with_weapon();
    match.key(Key::BACKSPACE, true);
    match.key(Key::RETURN, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::BACKFLIP, sim::MessageId::JUMP});
    match.set_state(sim::WormState::BUNGEE);
    match.key(Key::RETURN, false);
    match.key(Key::RETURN, true);
    match.key(Key::SPACE, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::FIRE, sim::MessageId::JUMP});
    CHECK(match.input.team(1).fire_action == Action::JUMP);
}

TEST_CASE("an aim-hold key of its own holds the walk like the aim keys") {
    BindingSet bindings = wa_bindings();
    bindings.bind(Action::AIM_HOLD, {{Key::H}});
    InputMatch match;
    match.input = MatchInput(ActionReader(EdgeModel::WA, bindings));
    match.start_turn();
    match.team(1).block.weapon = sim::Weapon::BAZOOKA;
    match.state.settings.walk_pause = 1;
    match.set_state(sim::WormState::WALKING);
    match.key(Key::LEFT, true);
    match.key(Key::H, true);
    CHECK(match.produce().empty());
    CHECK(match.input.team(1).aim_hold == AimHold::HOLDING);
}

TEST_CASE("the climb-in key is read only in a match with vehicles or mounted guns, once a press", "[vehicles]") {
    InputMatch match = turn_with_weapon();
    match.input = MatchInput(ActionReader(EdgeModel::WA, default_bindings()));
    match.start_turn();
    // Crafting is Bait & Tackle's too, but has nothing to climb into.
    match.state.setup.bt.on = true;
    match.state.setup.bt.crafting.on = true;
    match.tap(Key::E);
    CHECK(match.produce().empty());
    match.key(Key::E, true);
    CHECK(match.produce().empty());
    match.key(Key::E, false);
    CHECK(match.produce().empty());

    // Any of the three gives a match vehicles: some at the start, guns, or
    // only ones that come down later.
    for (const sim::VehicleSetup vehicles :
         {sim::VehicleSetup{.vehicles = 1}, sim::VehicleSetup{.guns = 1}, sim::VehicleSetup{.drop_percent = 5}}) {
        match.state.setup.bt.vehicles = vehicles;
        match.key(Key::E, true);
        const std::vector<sim::Command> commands = match.produce();
        REQUIRE(commands.size() == 1);
        CHECK(commands[0].id == sim::MessageId::CLIMB_IN);
        CHECK(testing::words(commands[0]) == std::vector<std::int32_t>{1});
        // Held, it asks no more.
        CHECK(match.produce().empty());
        match.key(Key::E, false);
        CHECK(match.produce().empty());
    }
}

TEST_CASE("a pad's right shoulder climbs in as the key does", "[vehicles]") {
    InputMatch match = turn_with_weapon();
    match.input = MatchInput(ActionReader(EdgeModel::WA, default_bindings()));
    match.start_turn();
    match.state.setup.bt.on = true;
    match.state.setup.bt.vehicles.guns = 2;
    static_cast<void>(match.devices.apply(GamepadButtonEvent{.button = GamepadButton::RIGHT_SHOULDER, .down = true}));
    CHECK(match.produce_ids() == Ids{sim::MessageId::CLIMB_IN});
}

TEST_CASE("a worm in a vehicle fires with no weapon chosen, and drives with the movement keys", "[vehicles]") {
    InputMatch match;
    match.start_turn();
    match.state.setup.bt.on = true;
    match.state.setup.bt.vehicles.vehicles = 1;
    match.set_state(sim::WormState::RIDING);
    REQUIRE(match.team(1).block.weapon == sim::Weapon::NONE);
    match.key(Key::SPACE, true);
    match.key(Key::RIGHT, true);
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_RIGHT, sim::MessageId::FIRE});
    CHECK(match.input.team(1).fire_held);
    // One press is one shot.
    CHECK(match.produce_ids() == Ids{sim::MessageId::WALK_RIGHT});
}
