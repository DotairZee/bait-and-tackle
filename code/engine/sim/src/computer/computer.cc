// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/computer.hh>

#include <computer/thinking.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <teams/team_records.hh>

#include <wh/sim/messages/target_choice.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/messages/weapon_choice.hh>
#include <wh/sim/messages/weapon_setting.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::sim {

namespace {

// The computer's own generator.
constexpr std::uint32_t RANDOM_MULTIPLIER = 0x19660D;
constexpr std::uint32_t RANDOM_INCREMENT = 0x3C6EF35F;

constexpr std::int32_t FIRST_STATE = 100;
constexpr std::int32_t FIRST_WAIT_FRAMES = 10;
constexpr std::int32_t MOST = 100;  // skill and level run from 0 to it

// The keys a step presses (ComputerBlock::command). -3 to 3 walk: a sign
// for the way, 2 a jump that way, 3 a backward jump.
enum class Keys : std::int32_t {
    JUMP_BACK_LEFT = -3,  // face right and jump twice
    JUMP_LEFT = -2,
    WALK_LEFT = -1,
    NONE = 0,
    WALK_RIGHT = 1,
    JUMP_RIGHT = 2,
    JUMP_BACK_RIGHT = 3,  // face left and jump twice
    END_TURN = 100,
    BACKFLIP = 101,
    FACE_LEFT = 102,
    FACE_RIGHT = 103,
    FIRE = 104,
    FIRE_RELEASED = 105,
    TAP_FIRE = 106,
    SET_FUSE = 107,
    SELECT_WEAPON = 108,
    SELECT_AND_SET_FUSE = 109,
    SELECT_AND_TARGET = 110,
    NEXT_WORM = 111,
    AIM_UP = 112,
    AIM_DOWN = 113,
};

// A logic version from which a computer's target word 4 is 1.
constexpr std::int32_t TARGET_WORD_VERSION = 0x103;

template <MessageType T>
void queue(std::vector<ComputerCommand>& commands, const T& sent, std::int32_t size) {
    const Payload words = encode(sent);
    ComputerCommand& command = commands.emplace_back();
    command.id = T::ID;
    command.size = size;
    std::ranges::copy_n(words.begin(), static_cast<std::ptrdiff_t>(command.words.size()), command.words.begin());
}

void queue_key(std::vector<ComputerCommand>& run, MessageId id, std::int32_t team) {
    ComputerCommand& command = run.emplace_back();
    command.id = id;
    command.size = sizeof(std::int32_t);
    command.words.front() = team;
}

void queue_selection(MatchState& match, const ComputerBlock& block, std::vector<ComputerCommand>& run) {
    queue(run,
          SelectWeapon{.team = block.team,
                       .worm = computer_turn_worm(match, block.team),
                       .weapon = static_cast<ids::Weapon>(block.plan[PLAN_WEAPON]),
                       .announce = 1},
          sizeof(SelectWeapon));
}

void queue_fuse(MatchState& match, const ComputerBlock& block, std::vector<ComputerCommand>& run) {
    queue(run,
          SetFuse{.team = block.team, .worm = computer_turn_worm(match, block.team), .value = block.fuse_seconds - 1},
          sizeof(SetFuse));
}

// The cursor's target: below logic version 259 a team object's flag makes
// the last two words 1.
void queue_target(MatchState& match, const ComputerBlock& block, std::vector<ComputerCommand>& run) {
    SetTarget target{.team = block.team,
                     .worm = computer_turn_worm(match, block.team),
                     .target_x = static_cast<std::int16_t>(block.target_x),
                     .target_y = static_cast<std::int16_t>(block.target_y),
                     .direction = block.target_word,
                     .handle = match.settings.logic_version >= TARGET_WORD_VERSION ? 1 : 0};
    if (match.setup.team_state_rule != 0) {
        target.direction = 1;
        target.handle = 1;
    }

    queue(run, target, sizeof(SetTarget));
}

// The step's keys, in the order they are pressed.
void queue_keys(MatchState& match, const ComputerBlock& block, std::vector<ComputerCommand>& run) {
    const std::int32_t team = block.team;

    switch (static_cast<Keys>(block.command)) {
    case Keys::JUMP_BACK_LEFT:
        queue_key(run, MessageId::FACE_RIGHT, team);
        queue_key(run, MessageId::JUMP, team);
        queue_key(run, MessageId::JUMP, team);
        return;
    case Keys::JUMP_LEFT:
        queue_key(run, MessageId::FACE_LEFT, team);
        queue_key(run, MessageId::JUMP, team);
        return;
    case Keys::WALK_LEFT:
        queue_key(run, MessageId::WALK_LEFT, team);
        return;
    case Keys::WALK_RIGHT:
        queue_key(run, MessageId::WALK_RIGHT, team);
        return;
    case Keys::JUMP_RIGHT:
        queue_key(run, MessageId::FACE_RIGHT, team);
        queue_key(run, MessageId::JUMP, team);
        return;
    case Keys::JUMP_BACK_RIGHT:
        queue_key(run, MessageId::FACE_LEFT, team);
        queue_key(run, MessageId::JUMP, team);
        queue_key(run, MessageId::JUMP, team);
        return;
    case Keys::END_TURN:
        queue_key(run, MessageId::END_TURN, team);
        return;
    case Keys::BACKFLIP:
        queue_key(run, MessageId::BACKFLIP, team);
        return;
    case Keys::FACE_LEFT:
        queue_key(run, MessageId::FACE_LEFT, team);
        return;
    case Keys::FACE_RIGHT:
        queue_key(run, MessageId::FACE_RIGHT, team);
        return;
    case Keys::FIRE:
        queue_key(run, MessageId::FIRE, team);
        return;
    case Keys::FIRE_RELEASED:
        queue_key(run, MessageId::FIRE_RELEASED, team);
        return;
    case Keys::TAP_FIRE:
        queue_key(run, MessageId::FIRE, team);
        queue_key(run, MessageId::FIRE_RELEASED, team);
        return;
    case Keys::SET_FUSE:
        queue_fuse(match, block, run);
        return;
    case Keys::SELECT_WEAPON:
        queue_selection(match, block, run);
        return;
    case Keys::SELECT_AND_SET_FUSE:
        queue_selection(match, block, run);
        queue_fuse(match, block, run);
        return;
    case Keys::SELECT_AND_TARGET:
        queue_selection(match, block, run);
        queue_target(match, block, run);
        return;
    case Keys::NEXT_WORM:
        queue_key(run, MessageId::NEXT_WORM, team);
        return;
    case Keys::AIM_UP:
        queue_key(run, MessageId::AIM_UP, team);
        return;
    case Keys::AIM_DOWN:
        queue_key(run, MessageId::AIM_DOWN, team);
        return;
    case Keys::NONE:
    default:
        return;
    }
}

// A slice of its thinking: true while it thinks on.
bool resume(Computer& computer, MatchDelivery& delivery) {
    ComputerRun& run = computer.run;

    if (run.thinking == ComputerThinking::FINISHED) {
        return false;
    }

    if (run.thinking == ComputerThinking::NOT_STARTED) {
        run.thinking = ComputerThinking::RUNNING;
        run.stack.frames.emplace_back(ThinkLoopFrame{});
        static_cast<void>(run_slice(computer, delivery));
        return true;
    }

    if (!run_slice(computer, delivery)) {
        run.thinking = ComputerThinking::FINISHED;
    }

    return true;
}

void remove_computer(MatchState& match, ObjectId self) {
    Computer& computer = match.objects.get<Computer>(self);
    if (computer.run.counted != 0) {
        --match.transient.sync.computer_thinking;
        computer.run.counted = 0;
    }

    match.objects.remove(self);
}

std::int32_t clamped(std::int32_t value) { return std::clamp(value, 0, MOST); }

}  // namespace

std::uint32_t step_computer_random(ComputerBlock& block) {
    block.random = block.random * RANDOM_MULTIPLIER + RANDOM_INCREMENT;
    return block.random;
}

std::int32_t computer_turn_worm(MatchState& match, std::int32_t team) {
    return static_cast<std::int32_t>(team_record(match, static_cast<std::uint32_t>(team)).active_worm);
}

std::vector<ComputerCommand> computer_keys(MatchState& match, const ComputerBlock& block) {
    std::vector<ComputerCommand> commands;
    queue_keys(match, block, commands);
    return commands;
}

void press_computer_keys(Computer& computer, MatchDelivery& delivery) {
    ComputerRun& run = computer.run;
    run.commands = computer_keys(delivery.context(), computer.block);
    computer.block.command = 0;

    for (std::size_t index = 0; index < run.commands.size(); ++index) {
        const ComputerCommand command = run.commands[index];
        run.going = -1;
        const ObjectId manager = find_registered(delivery.objects(), 0, RegistryKind::MANAGER);
        if (manager != NO_OBJECT) {
            delivery.send(
                manager,
                Message{.id = command.id, .sender = delivery.self(), .payload = command.words, .size = command.size});
        }

        // A command sent after the one that ended the turn takes the mark
        // away again.
        if (manager == NO_OBJECT || run.going < 0) {
            run.going = 0;
        }
    }

    run.commands.clear();
}

ObjectId construct_computer(MatchState& match, ObjectId team_id) {
    const TeamBlock& team = match.objects.get<Team>(team_id).block;
    Computer computer{};
    computer.keys = StreamKeys{.first = static_cast<std::uint8_t>(team.team),
                               .second = static_cast<std::uint8_t>(RegistryKind::COMPUTER)};
    ComputerBlock& block = computer.block;
    block.team = team.team;
    block.skill = clamped(-team.player);
    block.level = clamped(team.computer_level);
    block.random = match.data.random.match_random;
    block.state = FIRST_STATE;
    block.wait_frames = FIRST_WAIT_FRAMES;

    const auto team_index = static_cast<std::uint32_t>(team.team);
    const std::int32_t worms = team_record(match, team_index).worm_count;
    for (std::int32_t worm = 1; worm <= worms; ++worm) {
        if (worm_record(match, team_index, static_cast<std::uint32_t>(worm)).health != 0) {
            ++block.worms_alive;
        }
    }

    return match.objects.add(team_id, std::move(computer));
}

void end_computer_turn(MatchState& match, std::int32_t team) {
    const ObjectId self = find_registered(match.objects, team, RegistryKind::COMPUTER);
    if (self == NO_OBJECT) {
        return;
    }

    Computer& computer = match.objects.get<Computer>(self);
    if (computer.run.going < 0) {
        computer.run.going = 1;
        return;
    }

    remove_computer(match, self);
}

// Only message FRAME reaches it: it thinks a slice, and goes once its
// thinking is over or its turn ended on its own command.
void receive(Computer& computer, const Message& message, MatchDelivery& delivery) {
    if (message.id != MessageId::FRAME) {
        return;
    }

    if (!resume(computer, delivery) || computer.run.going > 0) {
        remove_computer(delivery.context(), delivery.self());
    }
}

}  // namespace wh::sim
