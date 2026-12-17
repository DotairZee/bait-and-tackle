// SPDX-License-Identifier: GPL-3.0-or-later
// Running a computer's thinking as frames (state/computer_thinking.hh): each
// frame's step runs until it pauses the slice, calls another frame or
// returns to its caller.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/computer.hh>
#include <wh/sim/state/weapon_def.hh>

#include <cstdint>
#include <utility>

namespace wh::sim {

enum class Flow : std::uint8_t {
    PAUSE,   // the slice ends here; the frame goes on from its step next frame
    CALL,    // a frame was pushed; this one goes on from its step when it returns
    RETURN,  // the frame is done and gives its value to its caller
};

struct Flowed {
    Flow flow = Flow::RETURN;
    std::int32_t value = 0;
};

[[nodiscard]] constexpr Flowed pause() { return {.flow = Flow::PAUSE}; }

[[nodiscard]] constexpr Flowed give(std::int32_t value) { return {.flow = Flow::RETURN, .value = value}; }

// Pushes the callee. It must be the caller's last act: the push may move
// the caller's frame.
template <typename Frame>
[[nodiscard]] Flowed call(Computer& computer, Frame callee) {
    computer.run.stack.frames.emplace_back(std::move(callee));
    return {.flow = Flow::CALL};
}

// What the last frame to return gave back.
[[nodiscard]] inline std::int32_t returned(const Computer& computer) { return computer.run.stack.returned; }

// Runs the thinking until it pauses (true) or its loop returns (false).
[[nodiscard]] bool run_slice(Computer& computer, MatchDelivery& delivery);

// Each frame's step.
[[nodiscard]] Flowed step(ThinkLoopFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(ThinkStepFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery);

// The path search (path_search.cc).
[[nodiscard]] Flowed step(FindSpotsFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(PathSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(PathWalkFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(PathJumpFrame& frame, Computer& computer, MatchDelivery& delivery);

// The shot search (shot_search.cc, throw_search.cc, line_search.cc,
// close_search.cc, placed_search.cc, strike_search.cc, high_point.cc).
[[nodiscard]] Flowed step(ShotSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(WeaponListFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(WeaponSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(ThrowSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(LineSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(CloseSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(PlacedSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(StrikeSearchFrame& frame, Computer& computer, MatchDelivery& delivery);
[[nodiscard]] Flowed step(HighPointFrame& frame, Computer& computer, MatchDelivery& delivery);

// State PLAN's work (plan_state.cc), from where the decision's frame stands:
// it gives 1, the decision's own answer, or calls a search that pauses.
[[nodiscard]] Flowed plan_step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery);

// State CARRY_OUT's work (carry_out.cc), in the same way: it may find the
// worm's spots and search again before it walks.
[[nodiscard]] Flowed carry_out_step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery);

// The work of states SHOT, LINE_FIRED, STRIKE_FIRED and CLOSE_STRUCK
// (walk_away.cc), in the same way: it finds the places it can go first.
[[nodiscard]] Flowed walk_away_step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery);

// Where a weapon's search puts its plan.
[[nodiscard]] inline ComputerPlan& plan_into(Computer& computer, PlanInto into) {
    return into == PlanInto::PLAN ? computer.block.plan : computer.run.candidate;
}

}  // namespace wh::sim
