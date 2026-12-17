// SPDX-License-Identifier: GPL-3.0-or-later
// States SHOT, LINE_FIRED, STRIKE_FIRED and CLOSE_STRUCK: once its worm can
// act after firing, the computer finds the places it can go and walks to
// the best of them away from where its shot landed, then starts again.
// After a straight shot it starts again at once while its team may still
// choose a weapon, to shoot again.
#include <computer/computer.hh>
#include <computer/places.hh>
#include <computer/plans.hh>
#include <computer/states.hh>
#include <computer/thinking.hh>
#include <match/registry.hh>
#include <world/entities.hh>

#include <cstddef>
#include <cstdint>
#include <span>

namespace wh::sim {

namespace {

// The decision's answer: it did its state's work.
constexpr std::int32_t ACTED = 1;

// Where the work stands after the search that pauses.
constexpr std::int32_t FOUND_ROUTE = 1;

constexpr std::size_t TEAM_CHOICE_OPEN_WORD = 3;  // the team may still choose its weapon

// The place a state walks away from, as the plan's two words, and what
// choosing a place keeps to.
struct AwayFrom {
    std::size_t x_word;
    std::size_t y_word;
    std::uint32_t flags;
};

constexpr std::uint32_t AWAY_ON_ITS_SIDE = KEEP_TO_TARGET_SIDE | FAR_FROM_TARGET;

[[nodiscard]] AwayFrom away_from(ComputerState state) {
    switch (state) {
    case ComputerState::SHOT:
        return {.x_word = THROW_HIT_X, .y_word = THROW_HIT_Y, .flags = AWAY_ON_ITS_SIDE};
    case ComputerState::LINE_FIRED:
        return {.x_word = LINE_HIT_X, .y_word = LINE_HIT_Y, .flags = AWAY_ON_ITS_SIDE};
    case ComputerState::STRIKE_FIRED:
        return {.x_word = TARGETED_HIT_X, .y_word = TARGETED_HIT_Y, .flags = AWAY_ON_ITS_SIDE};
    default:
        return {.x_word = CLOSE_X, .y_word = CLOSE_Y, .flags = 0};
    }
}

}  // namespace

Flowed walk_away_step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;
    const auto state = static_cast<ComputerState>(block.state);
    const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));

    if (frame.at == 0) {
        const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
        if (!worm_can_act(at.state)) {
            return give(ACTED);
        }

        if (state == ComputerState::LINE_FIRED && block.team_answer[TEAM_CHOICE_OPEN_WORD] != 0) {
            enter_state(block, ComputerState::START);
            return give(ACTED);
        }

        frame.at = FOUND_ROUTE;
        return call(computer, FindSpotsFrame{.x = at.x.raw(), .y = at.y.raw(), .route = 1});
    }

    if (returned(computer) != 0) {
        const AwayFrom away = away_from(state);
        const std::span<const ComputerSpot> route(block.route.data(), static_cast<std::size_t>(block.route_count));
        const std::int32_t place =
            pick_spot(match, block, worm, route, block.plan[away.x_word], block.plan[away.y_word], away.flags);
        if (place >= 0) {
            static_cast<void>(begin_walk(block, block.route.at(static_cast<std::size_t>(place)), ComputerState::START));
            return give(ACTED);
        }
    }

    enter_state(block, ComputerState::START);
    return give(ACTED);
}

}  // namespace wh::sim
