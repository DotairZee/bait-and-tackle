// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's walks. A walk is a list of 5-byte records in its path: a
// point (two 16-bit pixels) and the move from it to the next record's
// point, -1 or 1 to walk that way, -2 or 2 to jump, -3 or 3 to jump
// backwards, 4 to be put at the point and fall, 0 at the end. It is
// followed a step a frame while the worm stands, walks or aims; a step
// that goes wrong counts a failure and the planning starts again.
#include <computer/computer.hh>
#include <computer/states.hh>
#include <match/registry.hh>
#include <world/collision.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/worm_state.hh>

#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace wh::sim {

namespace {

constexpr std::int32_t RECORD_SIZE = 5;
constexpr std::int32_t STATE_WAIT_FRAMES = 10;

enum class Move : std::int32_t {
    END = 0,
    WALK_LEFT = -1,
    WALK_RIGHT = 1,
    PUT_DOWN = 4,
};

constexpr std::int32_t WALK_TOO_FAR = 32;  // pixels off the step's line a walk may stray
constexpr std::int32_t ARRIVED = 5;        // pixels from the step's end that count as there
constexpr std::int32_t ARRIVED_PAST = 3;   // how far short of the end, along the way, a walk may stop
constexpr std::int32_t MOST_STEP_FRAMES = 50;

// Pixels to 16.16: a shift that wraps, as the game's does.
std::int32_t to_fixed(std::int32_t pixels) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(pixels) << 16U);
}

std::int16_t path_word(const ComputerBlock& block, std::int32_t at) {
    const auto low = block.path.at(static_cast<std::size_t>(at));
    const auto high = block.path.at(static_cast<std::size_t>(at) + 1);
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(low | (high << 8U)));
}

std::int32_t path_move(const ComputerBlock& block, std::int32_t record) {
    return static_cast<std::int8_t>(block.path.at(static_cast<std::size_t>(record) + 4));
}

std::int32_t record_x(const ComputerBlock& block, std::int32_t record) { return path_word(block, record); }

std::int32_t record_y(const ComputerBlock& block, std::int32_t record) { return path_word(block, record + 2); }

// The walk went wrong: one more failure, and the planning starts again.
void fail(ComputerBlock& block) {
    ++block.failures;
    block.state_counter = 0;
    block.wait_frames = STATE_WAIT_FRAMES;
    block.state = static_cast<std::int32_t>(ComputerState::START);
}

// To the state the walk was for: its work waits ten frames.
void walked(ComputerBlock& block) {
    if (block.next_state == static_cast<std::int32_t>(ComputerState::CHARGE)) {
        block.unknown_2 = 0;
    }

    block.failures = 0;
    block.state = block.next_state;
}

ObjectId turn_worm_object(const ComputerBlock& block, MatchState& match) {
    return find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
}

// The worm put at a point of pixels, when it fits there.
bool put_worm(const ComputerBlock& block, MatchState& match, std::int32_t x, std::int32_t y) {
    return move_to(match, turn_worm_object(block, match), math::Fixed::from_raw(to_fixed(x)),
                   math::Fixed::from_raw(to_fixed(y)));
}

// The next step of the walk: false when the walk ended, well or not. At its
// end the worm is put at the last point; a fall is put at its start.
bool next_step(ComputerBlock& block, MatchState& match) {
    std::int32_t record = block.walk_cursor;
    block.step_frames = 0;
    block.step_action = path_move(block, record);
    if (block.step_action == static_cast<std::int32_t>(Move::END)) {
        const bool fits = put_worm(block, match, block.step_to_x, block.step_to_y);
        block.state_counter = 0;
        block.wait_frames = STATE_WAIT_FRAMES;
        if (fits) {
            walked(block);
        } else {
            ++block.failures;
            block.state = static_cast<std::int32_t>(ComputerState::START);
        }

        return false;
    }

    block.step_from_x = record_x(block, record);
    block.step_from_y = record_y(block, record);
    record += RECORD_SIZE;
    block.walk_cursor = record;
    block.step_to_x = record_x(block, record);
    block.step_to_y = record_y(block, record);
    if (block.step_action == static_cast<std::int32_t>(Move::PUT_DOWN) &&
        !put_worm(block, match, block.step_from_x, block.step_from_y)) {
        block.step_action = 0;
        fail(block);
        return false;
    }

    block.step_sent = 0;
    return true;
}

// A frame of the step: true while it goes on.
bool take_step(ComputerBlock& block, MatchState& match) {
    const Worm& worm = match.objects.get<Worm>(turn_worm_object(block, match));
    const EntityBlock& entity = worm.entity.block;
    const std::int32_t worm_x = entity.x.raw();
    const auto worm_y = static_cast<std::int16_t>(static_cast<std::uint32_t>(entity.y.raw()) >> 16U);
    const std::int32_t state = entity.state;
    const std::int32_t off = std::abs(worm_y - block.step_to_y) + std::abs((worm_x >> 16) - block.step_to_x);
    const std::int32_t move = block.step_action;

    switch (move) {
    case -1:
    case 1: {
        if (off > WALK_TOO_FAR) {
            fail(block);
        } else if (off <= ARRIVED && ((move < 0 && worm_x <= to_fixed(block.step_to_x + ARRIVED_PAST)) ||
                                      (move > 0 && worm_x >= to_fixed(block.step_to_x - ARRIVED_PAST)))) {
            block.step_action = 0;
        } else {
            block.command = move;
        }

        // A worm that is not walking has the step's time run on.
        if (state != static_cast<std::int32_t>(WormState::WALKING)) {
            ++block.step_frames;
            if (block.step_frames > MOST_STEP_FRAMES) {
                fail(block);
            }
        }

        return block.step_action != 0;
    }
    case -3:
    case -2:
    case 2:
    case 3:
        // The jump's keys go once; once the worm stands again it must be at
        // the step's end.
        if (block.step_sent == 0) {
            block.command = move;
            block.step_sent = 1;
            return true;
        }

        if (off > ARRIVED) {
            fail(block);
            return true;
        }

        block.step_action = 0;
        return false;
    case 4:
        if (off > ARRIVED) {
            ++block.step_frames;
            if (block.step_frames > MOST_STEP_FRAMES) {
                fail(block);
                return true;
            }
        }

        block.step_action = 0;
        return false;
    case 0:
        return false;
    default:
        return true;
    }
}

}  // namespace

bool begin_walk(ComputerBlock& block, const ComputerSpot& spot, ComputerState then) {
    block.state_counter = 0;
    block.wait_frames = STATE_WAIT_FRAMES;
    if (path_move(block, spot.walk) == static_cast<std::int32_t>(Move::END)) {
        if (then == ComputerState::CHARGE) {
            block.unknown_2 = 0;
        }

        block.state = static_cast<std::int32_t>(then);
        return false;
    }

    block.next_state = static_cast<std::int32_t>(then);
    block.state = static_cast<std::int32_t>(ComputerState::WALK);
    block.walk_start = static_cast<std::int32_t>(
        static_cast<std::uint16_t>(spot.x) | (static_cast<std::uint32_t>(static_cast<std::uint16_t>(spot.y)) << 16U));
    block.walk_start_index = spot.walk;
    block.walk_cursor = spot.walk;
    block.step_action = 0;
    block.step_frames = 0;
    block.step_to_x = spot.x;
    block.step_to_y = spot.y;
    return true;
}

// State WALK: while the worm stands, walks or aims, a frame of the step;
// a step done moves on to the next, and takes its first frame at once.
void follow_walk(ComputerBlock& block, MatchState& match) {
    const Worm& worm = match.objects.get<Worm>(turn_worm_object(block, match));
    if (!worm_can_act(worm.entity.block.state)) {
        return;
    }

    if (!take_step(block, match) && next_step(block, match)) {
        static_cast<void>(take_step(block, match));
    }
}

}  // namespace wh::sim
