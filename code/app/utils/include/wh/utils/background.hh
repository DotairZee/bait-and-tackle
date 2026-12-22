// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/utils/deep_thread.hh>

#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <utility>

namespace wh::utils {

// Work done on a thread of its own, so the frames go on while it runs: the
// app asks each frame whether it is done, and takes its result once. Work
// that throws is done too, and taking its result throws what it threw.
// Destroying it before it is done waits for it: quitting, or a match set up,
// waits as long as the work has left to run.
template <typename T>
class Background {
public:
    explicit Background(std::function<T()>&& work)
        : done_(std::make_shared<std::atomic<bool>>(false))
        , task_(std::make_shared<std::packaged_task<T()>>([task = std::move(work), finished = done_] {
            // However the work ends, it is done.
            const Finished guard{finished};
            return task();
        }))
        , result_(task_->get_future())
        , thread_([task = task_] { (*task)(); }) {}

    // Whether its result is there to take without a wait.
    [[nodiscard]] bool done() const { return done_->load(std::memory_order_acquire); }

    // Its result, waiting for it when it isn't done. Taken once.
    [[nodiscard]] T take() { return result_.get(); }

private:
    struct Finished {
        explicit Finished(std::shared_ptr<std::atomic<bool>> done) : flag(std::move(done)) {}

        Finished(const Finished&) = delete;
        Finished(Finished&&) = delete;
        Finished& operator=(const Finished&) = delete;
        Finished& operator=(Finished&&) = delete;

        ~Finished() { flag->store(true, std::memory_order_release); }

        std::shared_ptr<std::atomic<bool>> flag;
    };

    std::shared_ptr<std::atomic<bool>> done_;
    std::shared_ptr<std::packaged_task<T()>> task_;
    std::future<T> result_;
    // Last, so that it has ended before the rest goes.
    DeepThread thread_;
};

}  // namespace wh::utils
