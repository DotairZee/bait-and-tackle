// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/thinking.hh>

#include <computer/computer.hh>

#include <variant>

namespace wh::sim {

namespace {

// The step's results: what the decision gave back.
constexpr std::int32_t GIVES_UP = -1;
constexpr std::int32_t WAITS = 0;

}  // namespace

bool run_slice(Computer& computer, MatchDelivery& delivery) {
    ThinkStack& stack = computer.run.stack;

    while (!stack.frames.empty()) {
        const Flowed flowed =
            std::visit([&](auto& frame) { return step(frame, computer, delivery); }, stack.frames.back());
        if (flowed.flow == Flow::PAUSE) {
            return true;
        }

        // A frame that called another goes on when the callee returns.
        if (flowed.flow == Flow::RETURN) {
            stack.frames.pop_back();
            stack.returned = flowed.value;
        }
    }

    return false;
}

// The loop: a step, counted in the match's thinking count from before it
// until the next slice begins, so the count stays up between frames while
// the computer thinks; then the slice ends. A step that gives 0 ends the
// loop at the next slice.
Flowed step(ThinkLoopFrame& frame, Computer& computer, MatchDelivery& delivery) {
    TurnSync& sync = delivery.context().transient.sync;

    for (;;) {
        switch (frame.at) {
        case 0:
            computer.run.counted = 1;
            ++sync.computer_thinking;
            frame.at = 1;
            return call(computer, ThinkStepFrame{});
        case 1:
            frame.result = returned(computer);
            frame.at = 2;
            return pause();
        default:
            --sync.computer_thinking;
            computer.run.counted = 0;
            if (frame.result == 0) {
                return give(0);
            }

            frame.at = 0;
            break;
        }
    }
}

// The step: the decision, then its keys. It gives 0 when the computer
// gives up, else 1; it presses nothing while the decision waits or the
// team has no worm in its turn.
Flowed step(ThinkStepFrame& frame, Computer& computer, MatchDelivery& delivery) {
    if (frame.at == 0) {
        frame.at = 1;
        return call(computer, DecideFrame{});
    }

    const std::int32_t decided = returned(computer);
    if (decided == GIVES_UP) {
        return give(0);
    }

    if (decided == WAITS || computer_turn_worm(delivery.context(), computer.block.team) == 0) {
        return give(1);
    }

    press_computer_keys(computer, delivery);
    return give(1);
}

}  // namespace wh::sim
