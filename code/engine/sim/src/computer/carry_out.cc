// SPDX-License-Identifier: GPL-3.0-or-later
// State CARRY_OUT: the computer carries out its plan. It selects the worm
// the plan was made for. Back at that worm after planning for another, it
// arms the lock, finds the worm's spots again and searches again from the
// generator the plan was made with. Then it walks to the plan's spot and
// moves to the state that fires its kind of weapon.
#include <computer/computer.hh>
#include <computer/plans.hh>
#include <computer/states.hh>
#include <computer/thinking.hh>
#include <match/registry.hh>
#include <world/entities.hh>

#include <wh/sim/messages/message.hh>

#include <cstddef>
#include <cstdint>

namespace wh::sim {

namespace {

// The decision's answer: it did its state's work.
constexpr std::int32_t ACTED = 1;

// Where the work stands after a search that pauses.
constexpr std::int32_t FOUND_SPOTS = 1;
constexpr std::int32_t SEARCHED = 2;

// The position lock is armed, then it waits 50 frames.
constexpr std::int32_t LOCK_WAIT_FRAMES = 50;

// It walks to the spot the plan names in its word `spot_word`, then moves
// to `then`.
void walk_to_plan(ComputerBlock& block, std::size_t spot_word, ComputerState then) {
    const auto index = static_cast<std::size_t>(block.plan[spot_word]);
    static_cast<void>(begin_walk(block, block.spots.at(index), then));
}

// The walk to the plan's spot, by its kind; with no plan it starts again.
Flowed carry(ComputerBlock& block) {
    switch (static_cast<PlanKind>(block.plan[PLAN_KIND])) {
    case PlanKind::PLACED:
        walk_to_plan(block, PLACED_SPOT, ComputerState::PLACE_WEAPON);
        break;
    case PlanKind::LINE:
        walk_to_plan(block, LINE_SPOT, ComputerState::AIM_LINE);
        break;
    case PlanKind::THROWN:
        walk_to_plan(block, THROW_SPOT, ComputerState::PREPARE_SHOT);
        break;
    case PlanKind::TARGETED:
        walk_to_plan(block, TARGETED_SPOT, ComputerState::AIM_STRIKE);
        break;
    case PlanKind::CLOSE:
        walk_to_plan(block, CLOSE_SPOT, ComputerState::CLOSE_BLOW);
        break;
    default:
        enter_state(block, ComputerState::START);
        break;
    }

    return give(ACTED);
}

}  // namespace

Flowed carry_out_step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    switch (frame.at) {
    case 0: {
        const std::int32_t current = computer_turn_worm(match, block.team);
        if (current != block.plan[PLAN_WORM]) {
            block.next_state = static_cast<std::int32_t>(ComputerState::CARRY_OUT);
            enter_state(block, ComputerState::NEXT_WORM);
            return give(ACTED);
        }

        if (block.plan[PLAN_WORM] == block.route_worm) {
            return carry(block);
        }

        const ObjectId worm = find_worm(match.objects, block.team, current);
        if (block.state_counter == 0) {
            delivery.send(worm, Message{.id = MessageId::ARM_POSITION_LOCK, .sender = delivery.self()});
            block.wait_frames = LOCK_WAIT_FRAMES;
            block.state_counter = 1;
            return give(ACTED);
        }

        // Its spots are another worm's: it finds this worm's again.
        const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
        block.route_worm = current;
        frame.at = FOUND_SPOTS;
        return call(computer, FindSpotsFrame{.x = at.x.raw(), .y = at.y.raw()});
    }
    case FOUND_SPOTS:
        if (returned(computer) == 0) {
            block.next_state = static_cast<std::int32_t>(ComputerState::GIVE_UP);
            enter_state(block, ComputerState::NEXT_WORM);
            return give(ACTED);
        }

        // The search again, from the generator the plan was made with.
        block.random = static_cast<std::uint32_t>(block.plan[PLAN_RANDOM]);
        block.plan[PLAN_KIND] = 0;
        frame.at = SEARCHED;
        return call(computer, ShotSearchFrame{});
    default:
        return carry(block);
    }
}

}  // namespace wh::sim
