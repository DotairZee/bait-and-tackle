// SPDX-License-Identifier: GPL-3.0-or-later
#include <craft_orders.hh>

#include <wh/match_engine/engine.hh>
#include <wh/sim/state/crafting.hh>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace wh::match_engine {

namespace {

// How many orders `number` is ahead of the bench's next, the numbers going
// round: past half of them it is behind.
std::int32_t orders_ahead(const sim::CraftingBench& bench, std::int32_t number) {
    return (number - bench.next_order + sim::ORDER_NUMBERS) % sim::ORDER_NUMBERS;
}

}  // namespace

sim::Command order_command(const sim::CraftOrder& order) {
    return {.id = sim::MessageId::CRAFT_ORDER,
            .payload = {order.team, std::to_underlying(order.action), std::to_underlying(order.weapon), order.number},
            .size = sizeof(sim::CraftOrder)};
}

sim::CraftRefusal Engine::request_craft(sim::CraftOrder order) {
    if (match_.transient.sync.replaying != 0) {
        return sim::CraftRefusal::OFF;
    }

    const sim::CraftRefusal refusal = sim::craft_refusal(match_, order);
    if (refusal == sim::CraftRefusal::NONE) {
        if (match_.setup.bt.crafting.pace == sim::CraftingPace::SAME_TURN && order_waits(order.team)) {
            return sim::CraftRefusal::ORDER_WAITS;
        }

        order.number = sim::bench_of(match_, order.team)->next_order;
        keep_order(order, true);
    }

    return refusal;
}

bool Engine::order_waits(std::int32_t team) const {
    const sim::CraftingBench* const bench = sim::bench_of(match_, team);
    return bench != nullptr && std::ranges::any_of(waiting_orders_, [&](const WaitingOrder& waiting) {
               return sim::bench_of(match_, waiting.order.team) == bench;
           });
}

void Engine::keep_order(const sim::CraftOrder& order, bool unsent) {
    std::erase_if(waiting_orders_, [&](const WaitingOrder& waiting) { return waiting.order.team == order.team; });
    waiting_orders_.push_back({.order = order, .unsent = unsent});
}

// The waiting orders whose number is the bench's next, into the step this
// machine puts together; over a network only its own team's step is sent, so
// only that one takes them.
void Engine::add_craft_orders(std::vector<sim::Command>& commands) {
    if (session() != nullptr && match_.transient.active_teams.local <= 0) {
        return;
    }

    for (const WaitingOrder& waiting : waiting_orders_) {
        if (sim::bench_of(match_, waiting.order.team)->next_order == waiting.order.number) {
            commands.push_back(order_command(waiting.order));
        }
    }
}

// The orders the benches are past, whichever machine's step they came in. One
// ahead of its bench is a peer's that has played further than this machine.
void Engine::drop_taken_orders() {
    std::erase_if(waiting_orders_, [&](const WaitingOrder& waiting) {
        return orders_ahead(*sim::bench_of(match_, waiting.order.team), waiting.order.number) >= sim::ORDER_NUMBERS / 2;
    });
}

}  // namespace wh::match_engine
