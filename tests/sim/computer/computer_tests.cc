// SPDX-License-Identifier: GPL-3.0-or-later
// The computer player's life: when it is made and what it starts with, its
// slices of thinking and the match's thinking count, its keys, how it goes,
// and its record in the stream.
#include <computer/computer.hh>
#include <computer/plans.hh>
#include <computer/states.hh>
#include <computer/thinking.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>

#include <wh/sim/state/state_stream.hh>
#include <wh/sim/state/worm_state.hh>

#include <support/match_checks.hh>
#include <support/raw_payload.hh>
#include <support/test_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <utility>
#include <variant>
#include <vector>

using namespace wh::sim;
using wh::sim::testing::noted;
using wh::sim::testing::TestMatch;

namespace {

void send(TestMatch& match, std::uint32_t team, MessageId id, std::initializer_list<std::int32_t> words = {}) {
    const Payload payload = payload_of(words);
    match.deliver(match.teams[team - 1], Message{.id = id, .payload = payload, .size = PAYLOAD_SIZE});
}

ObjectId computer_of(const TestMatch& match, std::int32_t team) {
    return find_registered(match.state.objects, team, RegistryKind::COMPUTER);
}

// Team 1 with no player starts its turn, and gets its computer.
ObjectId computer_turn(TestMatch& match, std::int32_t player = -40) {
    match.team(1).block.player = player;
    send(match, 1, MessageId::TURN_STARTS, {1});
    return computer_of(match, 1);
}

void frame(TestMatch& match, ObjectId computer) { match.deliver(computer, Message{.id = MessageId::FRAME}); }

bool present(const TestMatch& match, ObjectId id) {
    const auto* node = match.state.objects.find(id);
    return node != nullptr && !node->removed;
}

std::int32_t state_of(ComputerState state) { return static_cast<std::int32_t>(state); }

// A fresh computer whose wait is over, in the state given.
struct Fresh {
    TestMatch match = TestMatch({1});
    ObjectId id;
    Computer* computer;

    explicit Fresh(ComputerState state) : id(computer_turn(match)), computer(&match.state.objects.get<Computer>(id)) {
        computer->block.state = state_of(state);
        computer->block.wait_frames = 0;
    }

    [[nodiscard]] ComputerBlock& block() const { return computer->block; }

    // Its decision for a frame, its wait over first, its keys kept to read.
    void step() {
        computer->block.wait_frames = 0;
        DecideFrame decision{};
        match.call(id, [&](auto&, MatchDelivery& delivery) {
            REQUIRE(wh::sim::step(decision, *computer, delivery).flow == Flow::RETURN);
        });
    }

    // Its worm, busy: neither standing, walking nor aiming.
    void busy() { match.worm(1, 1).entity.block.state = static_cast<std::int32_t>(WormState::CHARGING); }

    [[nodiscard]] std::int32_t weapon_in_hand() {
        ComputerAnswer team{};
        ask_team(match.team(1).block, team);
        return team[4];
    }

    [[nodiscard]] std::int32_t worm_aim() {
        ComputerAnswer worm{};
        ask_worm(match.worm(1, 1), worm);
        return worm[3];
    }
};

}  // namespace

TEST_CASE("a team with no player gets a computer for its turn, after its worms", "[computer]") {
    TestMatch match({3});
    match.team(1).block.computer_level = 60;
    match.record(1, 2).health = 0;
    const ObjectId id = computer_turn(match);
    REQUIRE(id != NO_OBJECT);
    CHECK(match.state.objects.at(match.teams[0]).children.slots().back() == id);

    const Computer& computer = match.state.objects.get<Computer>(id);
    CHECK(computer.keys == StreamKeys{.first = 1, .second = 18});
    const ComputerBlock& block = computer.block;
    CHECK(block.team == 1);
    CHECK(block.skill == 40);
    // The level before the turn eases it by 15.
    CHECK(block.level == 60);
    CHECK(match.team(1).block.computer_level == 45);
    // Its generator starts where the match's stands as the turn starts: the
    // turn's start drew before it, and nothing after.
    CHECK(block.random == match.state.data.random.match_random);
    CHECK(block.state == 100);
    CHECK(block.wait_frames == 10);
    CHECK(block.worms_alive == 2);
    CHECK(block.command == 0);
    CHECK(computer.run.thinking == ComputerThinking::NOT_STARTED);
}

TEST_CASE("a computer's skill and level are kept to 0 to 100", "[computer]") {
    TestMatch match({1});
    match.team(1).block.computer_level = 130;
    const Computer& computer = match.state.objects.get<Computer>(computer_turn(match, -150));
    CHECK(computer.block.skill == 100);
    CHECK(computer.block.level == 100);
}

TEST_CASE("a team with a player gets no computer", "[computer]") {
    TestMatch match({1});
    send(match, 1, MessageId::TURN_STARTS, {1});
    CHECK(computer_of(match, 1) == NO_OBJECT);
}

TEST_CASE("a computer thinks from its first frame; the match's thinking count stays up between frames", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    const Computer& computer = match.state.objects.get<Computer>(id);
    const TurnSync& sync = match.state.transient.sync;
    CHECK(sync.computer_thinking == 0U);

    for (int frames = 0; frames < 3; ++frames) {
        frame(match, id);
        CHECK(computer.run.thinking == ComputerThinking::RUNNING);
        CHECK(computer.run.counted == 1);
        CHECK(sync.computer_thinking == 1U);
    }

    // Only message FRAME moves it.
    match.deliver(id, Message{.id = MessageId::PRESENTATION});
    CHECK(sync.computer_thinking == 1U);
}

TEST_CASE("a computer that gives up thinks no more, and goes a frame later", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    frame(match, id);
    // Its step gave 0.
    std::get<ThinkLoopFrame>(match.state.objects.get<Computer>(id).run.stack.frames.front()).result = 0;

    // Its last step is uncounted, and the thinking ends.
    frame(match, id);
    CHECK(match.state.transient.sync.computer_thinking == 0U);
    CHECK(match.state.objects.get<Computer>(id).run.thinking == ComputerThinking::FINISHED);
    CHECK(present(match, id));

    frame(match, id);
    CHECK_FALSE(present(match, id));
    CHECK(match.state.transient.sync.computer_thinking == 0U);
}

TEST_CASE("the turn's end takes the computer away and uncounts its slice", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    frame(match, id);
    CHECK(match.state.transient.sync.computer_thinking == 1U);
    send(match, 1, MessageId::TURN_ENDS, {1});
    CHECK_FALSE(present(match, id));
    CHECK(match.state.transient.sync.computer_thinking == 0U);

    // A computer that has not thought yet goes as well.
    const ObjectId next = computer_turn(match);
    send(match, 1, MessageId::TURN_ENDS, {1});
    CHECK_FALSE(present(match, next));
    CHECK(match.state.transient.sync.computer_thinking == 0U);

    // A team with no computer has none to end.
    end_computer_turn(match.state, 1);
}

TEST_CASE("a turn that ends on the computer's own command takes it away after its slice", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    frame(match, id);
    Computer& computer = match.state.objects.get<Computer>(id);
    computer.run.going = -1;
    end_computer_turn(match.state, 1);
    CHECK(computer.run.going == 1);
    CHECK(present(match, id));

    frame(match, id);
    CHECK_FALSE(present(match, id));
    CHECK(match.state.transient.sync.computer_thinking == 0U);
}

TEST_CASE("each of the computer's keys gives the commands a player's would, in order", "[computer]") {
    TestMatch match({2});
    match.team(1).block.player = -1;
    team_record(match.state, 1).active_worm = 2;

    struct Case {
        std::int32_t keys;
        std::vector<MessageId> ids;
    };

    using enum MessageId;
    const std::vector<Case> cases{
        {-3, {FACE_RIGHT, JUMP, JUMP}},
        {-2, {FACE_LEFT, JUMP}},
        {-1, {WALK_LEFT}},
        {0, {}},
        {1, {WALK_RIGHT}},
        {2, {FACE_RIGHT, JUMP}},
        {3, {FACE_LEFT, JUMP, JUMP}},
        {4, {}},
        {99, {}},
        {100, {END_TURN}},
        {101, {BACKFLIP}},
        {102, {FACE_LEFT}},
        {103, {FACE_RIGHT}},
        {104, {FIRE}},
        {105, {FIRE_RELEASED}},
        {106, {FIRE, FIRE_RELEASED}},
        {107, {SET_FUSE}},
        {108, {SELECT_WEAPON}},
        {109, {SELECT_WEAPON, SET_FUSE}},
        {110, {SELECT_WEAPON, SET_TARGET}},
        {111, {NEXT_WORM}},
        {112, {AIM_UP}},
        {113, {AIM_DOWN}},
        {114, {}},
    };

    for (const Case& test : cases) {
        ComputerBlock block{};
        block.team = 1;
        block.command = test.keys;
        const std::vector<ComputerCommand> commands = computer_keys(match.state, block);
        std::vector<MessageId> ids;
        ids.reserve(commands.size());

        for (const ComputerCommand& command : commands) {
            ids.push_back(command.id);
        }

        CHECK(ids == test.ids);
    }
}

TEST_CASE("the computer's weapon, fuse and target commands carry its team, its worm and its plan", "[computer]") {
    TestMatch match({2});
    team_record(match.state, 1).active_worm = 2;
    ComputerBlock block{};
    block.team = 1;
    block.plan[PLAN_WEAPON] = 21;
    block.fuse_seconds = 3;
    block.target_x = 0x10123;
    block.target_y = -5;
    block.target_word = -1;

    block.command = 109;
    const std::vector<ComputerCommand> fused = computer_keys(match.state, block);
    REQUIRE(fused.size() == 2);
    CHECK(fused[0].words == std::array<std::int32_t, 5>{1, 2, 21, 1, 0});
    CHECK(fused[0].size == 16);
    CHECK(fused[1].words == std::array<std::int32_t, 5>{1, 2, 2, 0, 0});
    CHECK(fused[1].size == 12);

    // The target's pixels are two 16-bit halves of one word.
    block.command = 110;
    match.state.settings.logic_version = 0x103;
    const std::vector<ComputerCommand> targeted = computer_keys(match.state, block);
    REQUIRE(targeted.size() == 2);
    CHECK(targeted[1].words == std::array<std::int32_t, 5>{1, 2, static_cast<std::int32_t>(0xFFFB0123U), -1, 1});
    CHECK(targeted[1].size == 20);

    match.state.settings.logic_version = 0x102;
    CHECK(computer_keys(match.state, block)[1].words[4] == 0);

    // A team object's flag below logic version 259 makes the last two
    // words 1.
    match.state.setup.team_state_rule = 1;
    CHECK(computer_keys(match.state, block)[1].words ==
          std::array<std::int32_t, 5>{1, 2, static_cast<std::int32_t>(0xFFFB0123U), 1, 1});

    // A plain key carries the team alone.
    block.command = 1;
    const std::vector<ComputerCommand> walk = computer_keys(match.state, block);
    CHECK(walk[0].words == std::array<std::int32_t, 5>{1, 0, 0, 0, 0});
    CHECK(walk[0].size == 4);
}

TEST_CASE("the computer's keys reach its worm through the manager, and the step's keys are cleared", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    match.team(1).block.has_turn = 1;
    Computer& computer = match.state.objects.get<Computer>(id);
    computer.block.command = 102;
    match.call(id, [&](auto&, MatchDelivery& delivery) { press_computer_keys(computer, delivery); });
    CHECK(match.worm(1, 1).block.facing == -1);
    CHECK(computer.block.command == 0);
    CHECK(computer.run.commands.empty());
    CHECK(computer.run.going == 0);

    // A turn ended by the computer's own key: it goes after the slice.
    match.manager().turn.team = 1;
    computer.block.command = 100;
    match.call(id, [&](auto&, MatchDelivery& delivery) { press_computer_keys(computer, delivery); });
    CHECK(computer.run.going == 1);
    computer.run.going = 0;

    // With no manager the keys go nowhere.
    match.manager().keys.second = 0;
    computer.block.command = 103;
    match.call(id, [&](auto&, MatchDelivery& delivery) { press_computer_keys(computer, delivery); });
    CHECK(match.worm(1, 1).block.facing == -1);
    CHECK(computer.run.commands.empty());
    CHECK(computer.run.going == 0);
}

TEST_CASE("a step whose decision acted presses nothing once its team has no worm in its turn", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    Computer& computer = match.state.objects.get<Computer>(id);
    computer.block.command = 102;
    computer.run.stack.frames.assign(1, ThinkStepFrame{.at = 1});
    computer.run.stack.returned = 1;
    team_record(match.state, 1).active_worm = 0;
    bool paused = true;
    match.call(id, [&](auto&, MatchDelivery& delivery) { paused = run_slice(computer, delivery); });
    CHECK_FALSE(paused);
    CHECK(computer.run.stack.returned == 1);
    CHECK(computer.block.command == 102);
    CHECK(computer.run.commands.empty());
}

TEST_CASE("a computer is written to the stream as WA.exe saves it, and read back to think again", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    frame(match, id);
    Computer& computer = match.state.objects.get<Computer>(id);
    computer.block.plan[3] = 77;
    computer.block.spots[5].x = -9;

    const StateImage written = write_state(match.state);
    const auto read = read_state(written, match.state.settings);
    REQUIRE(read.has_value());
    const ObjectId copy = find_registered(read->objects, 1, RegistryKind::COMPUTER);
    REQUIRE(copy != NO_OBJECT);
    const Computer& again = read->objects.get<Computer>(copy);
    CHECK(again.block == computer.block);
    CHECK(again.keys == computer.keys);
    CHECK(again.run == ComputerRun{});
}

TEST_CASE("each frame the computer asks its team, the manager and its worm", "[computer]") {
    TestMatch match({2, 1});
    match.team(1).block.worm = 2;
    team_record(match.state, 1).active_worm = 2;
    const ObjectId id = computer_turn(match);
    Team& team = match.team(1);
    team.block.has_turn = 1;
    team.block.busy = 2;
    team.block.weapon_choice_open = 3;
    team.block.weapon = static_cast<wh::ids::Weapon>(7);
    team.block.ammo_owed = 4;
    ManagerTurnBlock& turn = match.manager().turn;
    turn.team = 1;
    turn.worm = 2;
    turn.round_over = 5;
    turn.sudden_death = 1;
    turn.retreat_active = 6;
    turn.round_time_left_ms = 9000;
    turn.turn_time_left_ms = 4000;
    Worm& worm = match.worm(1, 2);
    worm.entity.block.state = static_cast<std::int32_t>(WormState::IDLE);
    worm.block.aim_angle = 0x4000;
    worm.block.weapon_power = wh::math::Fixed::from_raw(0x8000);
    worm.block.shots = 1;
    worm.block.shot_limit = 2;
    worm.block.rope_used = 3;
    worm.block.rope_flying = 4;
    worm.block.knocked_into_flight = 5;
    worm.block.roster_copy[0] = 0x64;
    worm.block.cannot_walk = 1;
    match.record(1, 2).killer_team = 2;
    match.record(1, 2).killer_slot = 1;

    frame(match, id);
    const ComputerBlock& block = match.state.objects.get<Computer>(id).block;
    CHECK(std::ranges::equal(std::span(block.team_answer).first(6), std::array{0, 1, 2, 3, 7, 4}));
    CHECK(std::ranges::equal(std::span(block.game_answer).first(10),
                             std::array{1, 5, block.game_answer[2], 1, 4000, 6, 9000, 1, 2, block.game_answer[9]}));
    CHECK(std::ranges::equal(std::span(block.worm_answer).first(10),
                             std::array{1, 2, 101, 0x4000, 0x8000, 1, 2, 3, 4, 5}));
    // Then the worm's roster record, whose health comes first and whose
    // artillery byte is the worm's cannot-walk.
    CHECK(block.worm_answer[10] == 0x64);
    CHECK(((static_cast<std::uint32_t>(block.worm_answer[16]) >> 16) & 0xFFU) == 1U);
    CHECK(block.revenge_team == 2);
    CHECK(block.revenge_worm == 1);
    // It waits ten frames before its first state's work.
    CHECK(block.wait_frames == 9);

    // The turn's time left is 0 while the worm retreats, -1 between turns,
    // and the turn's team is 0 once the worm's turn ended.
    turn.retreat_time_ms = 3000;
    turn.worm_turn_ended = 1;
    frame(match, id);
    CHECK(block.game_answer[4] == 0);
    CHECK(block.game_answer[0] == 0);
    turn.team = 0;
    frame(match, id);
    CHECK(block.game_answer[4] == -1);

    // Sudden death's turns count as sudden death; a round still being
    // played is not over.
    turn.sudden_death = 0;
    turn.sudden_death_turns = 2;
    match.state.data.random.game_state = GameState::PLAYING;
    match.state.settings.win_condition = WinCondition::PLAYERS_SURVIVE;
    match.state.settings.roster[1].player = 0;
    frame(match, id);
    CHECK(block.game_answer[3] == 1);
    CHECK(block.game_answer[2] == 0);
}

TEST_CASE("while its team's worm is done the computer waits, keeping last frame's other answers", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    frame(match, id);
    const ComputerBlock& block = match.state.objects.get<Computer>(id).block;
    const ComputerAnswer before = block.game_answer;
    match.team(1).block.worm_done = 1;
    match.manager().turn.worm = 7;
    frame(match, id);
    CHECK(block.team_answer[0] == 1);
    CHECK(block.game_answer == before);
    CHECK(block.wait_frames == 9);
}

TEST_CASE("the computer gives up when its team has no worm in its turn, the worm is gone or waits to come in",
          "[computer]") {
    for (int test = 0; test < 3; ++test) {
        TestMatch match({1});
        const ObjectId id = computer_turn(match);
        if (test == 0) {
            team_record(match.state, 1).active_worm = 0;
        } else if (test == 1) {
            match.state.objects.remove(match.worm_id(1, 1));
        } else {
            match.worm(1, 1).entity.block.state = static_cast<std::int32_t>(WormState::AWAITING_SPAWN);
        }

        // It gives up in its first step: the thinking ends at the next
        // slice, and it goes at the one after.
        frame(match, id);
        frame(match, id);
        CHECK(match.state.objects.get<Computer>(id).run.thinking == ComputerThinking::FINISHED);
        frame(match, id);
        CHECK_FALSE(present(match, id));
    }
}

TEST_CASE("after ten frames the computer starts its planning, and ten frames later arms its worm's lock",
          "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    const ComputerBlock& block = match.state.objects.get<Computer>(id).block;

    for (int frames = 0; frames < 11; ++frames) {
        CHECK(block.state == 100);
        frame(match, id);
    }

    CHECK(block.state == 123);
    CHECK(block.wait_frames == 10);

    const WormBlock& worm = match.worm(1, 1).block;
    for (int frames = 0; frames < 11; ++frames) {
        CHECK(block.state_counter == 0);
        frame(match, id);
    }

    // Its first visit to the state arms the worm's position lock and waits
    // 50 frames.
    CHECK(block.state == 123);
    CHECK(block.state_counter == 1);
    CHECK(block.wait_frames == 50);
    CHECK(worm.position_lock_state == PositionLock::ARMED);

    // After the wait it plans for its worm: the search for where it can go
    // pauses, and the decision goes on from there in the next frame.
    for (int frames = 0; frames < 51; ++frames) {
        CHECK(block.planning_worm == 0);
        frame(match, id);
    }

    CHECK(block.planning_worm == 1);
    CHECK(block.route_worm == 1);
    for (int frames = 0; frames < 100 && block.state == 123; ++frames) {
        frame(match, id);
    }

    CHECK(block.state != 123);
    CHECK_FALSE(noted(match.state, "a computer player's decision"));
}

TEST_CASE("a computer in a state outside WA.exe's list does nothing", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    Computer& computer = match.state.objects.get<Computer>(id);
    computer.block.state = 127;
    computer.block.wait_frames = 0;
    const ComputerBlock before = computer.block;
    frame(match, id);
    CHECK(computer.block.state == 127);
    CHECK(computer.block.command == before.command);
    CHECK_FALSE(noted(match.state, "a computer player's decision"));
}

TEST_CASE("a computer in state DONE gives up its thinking", "[computer]") {
    TestMatch match({1});
    const ObjectId id = computer_turn(match);
    Computer& computer = match.state.objects.get<Computer>(id);
    computer.block.state = 101;
    computer.block.wait_frames = 0;
    frame(match, id);
    frame(match, id);
    CHECK(computer.run.thinking == ComputerThinking::FINISHED);
}

TEST_CASE("each frame the computer's state takes its step", "[computer]") {
    // A walk whose path is at its end: the walk is over at once.
    Fresh walk(ComputerState::WALK);
    frame(walk.match, walk.id);
    CHECK(walk.block().state != static_cast<std::int32_t>(ComputerState::WALK));
    CHECK(walk.block().wait_frames == 10);

    Fresh prepare(ComputerState::PREPARE_SHOT);
    frame(prepare.match, prepare.id);
    CHECK(prepare.block().state == static_cast<std::int32_t>(ComputerState::AIM));

    // Turning comes first.
    Fresh aim(ComputerState::AIM);
    aim.block().plan[PLAN_FACING] = 1;
    frame(aim.match, aim.id);
    CHECK(aim.block().plan[PLAN_FACING] == 0);
    CHECK(aim.block().state == static_cast<std::int32_t>(ComputerState::AIM));

    // A worm that neither aims nor charges starts the planning again.
    Fresh charge(ComputerState::CHARGE);
    charge.block().plan[PLAN_POWER] = 1;
    frame(charge.match, charge.id);
    CHECK(charge.block().state == static_cast<std::int32_t>(ComputerState::START));

    Fresh still(ComputerState::WAIT_STILL);
    still.block().next_state = static_cast<std::int32_t>(ComputerState::GIVE_UP);
    frame(still.match, still.id);
    CHECK(still.block().state == static_cast<std::int32_t>(ComputerState::GIVE_UP));

    Fresh target(ComputerState::TARGET);
    frame(target.match, target.id);
    CHECK(target.block().state == static_cast<std::int32_t>(ComputerState::TARGET_CHOSEN));

    // A plan made for another worm: that worm is selected first.
    Fresh carry_out(ComputerState::CARRY_OUT);
    carry_out.block().plan[0] = 2;
    frame(carry_out.match, carry_out.id);
    CHECK(carry_out.block().state == static_cast<std::int32_t>(ComputerState::NEXT_WORM));
    CHECK(carry_out.block().next_state == static_cast<std::int32_t>(ComputerState::CARRY_OUT));

    Fresh next(ComputerState::NEXT_WORM);
    next.block().next_state = static_cast<std::int32_t>(ComputerState::GIVE_UP);
    frame(next.match, next.id);
    CHECK(next.block().state == static_cast<std::int32_t>(ComputerState::GIVE_UP));

    Fresh give_up(ComputerState::GIVE_UP);
    frame(give_up.match, give_up.id);
    CHECK(give_up.block().state == static_cast<std::int32_t>(ComputerState::DONE));
}

TEST_CASE("a straight shot's aim strays by the skill, then the worm faces, aims and fires", "[computer]") {
    // The weapon chosen when not in hand; at skill 100 the aim does not
    // stray, but the generator is drawn.
    Fresh line(ComputerState::AIM_LINE);
    line.block().skill = 100;
    line.block().plan[PLAN_WEAPON] = line.weapon_in_hand() + 1;
    line.block().plan[LINE_ANGLE] = 0x8000;
    const std::uint32_t random = line.block().random;
    line.step();
    CHECK(line.block().command == 108);
    CHECK(line.block().plan[LINE_ANGLE] == 0x8000);
    CHECK(line.block().random == random * 0x19660DU + 0x3C6EF35FU);
    CHECK(line.block().state == state_of(ComputerState::LINE_AIMING));
    CHECK(line.block().wait_frames == 10);

    // At skill 0 it strays to a multiple of 0x200, kept to straight down
    // and straight up.
    for (const std::int32_t angle : {0, 0x10000}) {
        for (std::uint32_t seed = 0; seed < 8; ++seed) {
            Fresh wild(ComputerState::AIM_LINE);
            wild.block().skill = 0;
            wild.block().random = seed;
            wild.block().plan[PLAN_WEAPON] = wild.weapon_in_hand();
            wild.block().plan[LINE_ANGLE] = angle;
            wild.step();
            CHECK(wild.block().command == 0);
            CHECK(wild.block().plan[LINE_ANGLE] % 0x200 == 0);
            CHECK(wild.block().plan[LINE_ANGLE] >= 0);
            CHECK(wild.block().plan[LINE_ANGLE] <= 0x10000);
        }
    }

    // It turns first, either way, then aims a key a frame, then fires.
    Fresh aiming(ComputerState::LINE_AIMING);
    ComputerBlock& block = aiming.block();
    block.plan[LINE_FACING] = 1;
    aiming.step();
    CHECK(block.command == 103);
    CHECK(block.plan[LINE_FACING] == 0);
    block.plan[LINE_FACING] = -1;
    aiming.step();
    CHECK(block.command == 102);
    block.plan[LINE_ANGLE] = aiming.worm_aim() + 0x200;
    aiming.step();
    CHECK(block.command == 112);
    block.plan[LINE_ANGLE] = aiming.worm_aim() - 0x200;
    aiming.step();
    CHECK(block.command == 113);
    CHECK(block.state == state_of(ComputerState::LINE_AIMING));
    block.plan[LINE_ANGLE] = aiming.worm_aim();
    aiming.step();
    CHECK(block.command == 106);
    CHECK(block.state == state_of(ComputerState::LINE_FIRED));

    // A worm that cannot aim waits.
    Fresh busy(ComputerState::LINE_AIMING);
    busy.busy();
    busy.block().plan[LINE_FACING] = 1;
    busy.step();
    CHECK(busy.block().command == 0);
    CHECK(busy.block().plan[LINE_FACING] == 1);
    CHECK(busy.block().state == state_of(ComputerState::LINE_AIMING));
}

TEST_CASE("a placed weapon is chosen with a 5-second fuse, set down facing the enemy, and run from", "[computer]") {
    Fresh place(ComputerState::PLACE_WEAPON);
    place.step();
    CHECK(place.block().command == 109);
    CHECK(place.block().fuse_seconds == 5);
    CHECK(place.block().state == state_of(ComputerState::PLACE_FACING));

    Fresh facing(ComputerState::PLACE_FACING);
    facing.block().plan[PLACED_FACING] = -1;
    facing.step();
    CHECK(facing.block().command == 102);
    CHECK(facing.block().state == state_of(ComputerState::PLACE_FACING));
    facing.step();
    CHECK(facing.block().command == 106);
    CHECK(facing.block().state == state_of(ComputerState::PLACED));

    Fresh busy(ComputerState::PLACE_FACING);
    busy.busy();
    busy.step();
    CHECK(busy.block().command == 0);
    CHECK(busy.block().state == state_of(ComputerState::PLACE_FACING));

    // The place on the route, its walk empty: it starts again at once.
    Fresh run(ComputerState::PLACED);
    run.block().plan[PLACED_ROUTE] = 2;
    run.block().route[2] = ComputerSpot{.x = 10, .y = 20, .walk = 0};
    run.step();
    CHECK(run.block().state == state_of(ComputerState::START));
    CHECK(run.block().wait_frames == 10);

    Fresh stopped(ComputerState::PLACED);
    stopped.busy();
    stopped.step();
    CHECK(stopped.block().state == state_of(ComputerState::PLACED));
}

TEST_CASE("a strike's target strays across by the skill, then it is called in", "[computer]") {
    Fresh strike(ComputerState::AIM_STRIKE);
    ComputerBlock& block = strike.block();
    block.skill = 100;
    block.plan[TARGETED_RELEASE_X] = 300 * 0x10000 + 0x8000;
    block.plan[TARGETED_AIM_Y] = -5 * 0x10000;
    block.plan[TARGETED_DIRECTION] = -1;
    strike.step();
    CHECK(block.plan[TARGETED_RELEASE_X] == 300 * 0x10000 + 0x8000);
    CHECK(block.target_x == 300);
    CHECK(block.target_y == -5);
    CHECK(block.target_word == -1);
    CHECK(block.command == 110);
    CHECK(block.state == state_of(ComputerState::STRIKE_FIRE));

    // At skill 0, up to 100 pixels either way: twice the draw, a hundredfold.
    Fresh wild(ComputerState::AIM_STRIKE);
    wild.block().skill = 0;
    wild.block().random = 5;
    wild.block().plan[TARGETED_RELEASE_X] = 300 * 0x10000;
    wild.step();
    const std::uint32_t drawn = 5U * 0x19660DU + 0x3C6EF35FU;
    const std::int32_t stray = (static_cast<std::int32_t>((drawn >> 8U) & 0xFFFFU) - 0x8000) * 100 * 2;
    CHECK(wild.block().plan[TARGETED_RELEASE_X] == 300 * 0x10000 + stray);
    CHECK(wild.block().target_x == (300 * 0x10000 + stray) >> 16);

    for (const auto& [from, to] : {std::pair{ComputerState::STRIKE_FIRE, ComputerState::STRIKE_FIRED},
                                   std::pair{ComputerState::TARGET_CHOSEN, ComputerState::TARGET_FIRED}}) {
        Fresh fire(from);
        fire.step();
        CHECK(fire.block().command == 106);
        CHECK(fire.block().state == state_of(to));

        Fresh busy(from);
        busy.busy();
        busy.step();
        CHECK(busy.block().command == 0);
        CHECK(busy.block().state == state_of(from));
    }

    Fresh fired(ComputerState::TARGET_FIRED);
    fired.step();
    CHECK(fired.block().command == 0);
    CHECK(fired.block().state == state_of(ComputerState::START));

    Fresh waiting(ComputerState::TARGET_FIRED);
    waiting.busy();
    waiting.step();
    CHECK(waiting.block().state == state_of(ComputerState::TARGET_FIRED));
}

TEST_CASE("a close-combat weapon is chosen, and the worm faces the enemy and strikes", "[computer]") {
    Fresh blow(ComputerState::CLOSE_BLOW);
    blow.block().plan[PLAN_WEAPON] = blow.weapon_in_hand() + 1;
    blow.step();
    CHECK(blow.block().command == 108);
    CHECK(blow.block().state == state_of(ComputerState::CLOSE_FACING));

    Fresh in_hand(ComputerState::CLOSE_BLOW);
    in_hand.block().plan[PLAN_WEAPON] = in_hand.weapon_in_hand();
    in_hand.step();
    CHECK(in_hand.block().command == 0);

    Fresh facing(ComputerState::CLOSE_FACING);
    facing.block().plan[CLOSE_FACING_WAY] = 1;
    facing.step();
    CHECK(facing.block().command == 103);
    facing.step();
    CHECK(facing.block().command == 106);
    CHECK(facing.block().state == state_of(ComputerState::CLOSE_STRUCK));

    Fresh busy(ComputerState::CLOSE_FACING);
    busy.busy();
    busy.step();
    CHECK(busy.block().state == state_of(ComputerState::CLOSE_FACING));
}

TEST_CASE("after firing, a computer with nowhere to go starts again", "[computer]") {
    // No ground in this match: no places are found.
    for (const ComputerState state :
         {ComputerState::SHOT, ComputerState::LINE_FIRED, ComputerState::STRIKE_FIRED, ComputerState::CLOSE_STRUCK}) {
        Fresh fired(state);
        frame(fired.match, fired.id);
        CHECK(fired.block().state == state_of(ComputerState::START));
    }
}
