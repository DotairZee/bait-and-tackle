// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot's work shared out between threads.
#pragma once

#include <wh/utils/background.hh>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <vector>

namespace wh::bot {

// How many items a stage hands `workers` threads at once: a few for each, as
// a stage waits for its longest item, and one long flight would keep the
// others idle; one at a time with no other thread.
[[nodiscard]] constexpr std::size_t batch_for(std::size_t workers) {
    constexpr std::size_t EACH = 5;
    return workers <= 1 ? 1 : workers * EACH;
}

// `work` for each of `count` items, on up to `workers` threads at once, its
// results in the items' order.
template <typename Result, typename Work>
std::vector<Result> in_parallel(std::size_t count, std::size_t workers, const Work& work) {
    std::vector<Result> results(count);
    if (workers <= 1 || count <= 1) {
        for (std::size_t index = 0; index < count; ++index) {
            results[index] = work(index);
        }

        return results;
    }

    std::atomic<std::size_t> next = 0;
    const auto run = [&] {
        for (std::size_t index = next++; index < count; index = next++) {
            results[index] = work(index);
        }
    };

    std::vector<utils::Background<void>> running;
    for (std::size_t worker = 1; worker < std::min(workers, count); ++worker) {
        running.emplace_back(run);
    }

    run();
    for (utils::Background<void>& one : running) {
        one.take();
    }

    return results;
}

}  // namespace wh::bot
