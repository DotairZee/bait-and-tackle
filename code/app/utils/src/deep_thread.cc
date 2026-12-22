// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/utils/deep_thread.hh>

#ifdef _WIN32
#include <thread>  // NOLINT(portability-restrict-system-includes): work beside the frames is a thread of its own
#else
#include <cstddef>
#include <pthread.h>
#include <system_error>
#endif

#include <functional>
#include <memory>
#include <utility>

namespace wh::utils {

#ifdef _WIN32

struct DeepThread::Running {
    std::thread thread;
};

DeepThread::DeepThread(std::function<void()>&& work) : running_(new Running{std::thread(std::move(work))}) {}

void DeepThread::Join::operator()(Running* running) const {
    const std::unique_ptr<Running> ending(running);
    ending->thread.join();
}

#else

namespace {

constexpr std::size_t STACK_BYTES = std::size_t{8} * 1024 * 1024;

void check(int error, const char* what) {
    if (error != 0) {
        throw std::system_error(error, std::generic_category(), what);
    }
}

// How the thread is made; the system's record of it goes with it.
class Attributes {
public:
    Attributes() { check(::pthread_attr_init(&attributes_), "a thread's attributes"); }

    Attributes(const Attributes&) = delete;
    Attributes(Attributes&&) = delete;
    Attributes& operator=(const Attributes&) = delete;
    Attributes& operator=(Attributes&&) = delete;

    ~Attributes() { ::pthread_attr_destroy(&attributes_); }

    [[nodiscard]] pthread_attr_t* get() { return &attributes_; }

private:
    pthread_attr_t attributes_{};
};

void* run(void* work) {
    (*static_cast<std::function<void()>*>(work))();
    return nullptr;
}

}  // namespace

struct DeepThread::Running {
    std::function<void()> work;
    pthread_t thread{};
};

DeepThread::DeepThread(std::function<void()>&& work) {
    auto running = std::make_unique<Running>(std::move(work));
    Attributes attributes;
    check(::pthread_attr_setstacksize(attributes.get(), STACK_BYTES), "a thread's stack");
    check(::pthread_create(&running->thread, attributes.get(), run, &running->work), "a thread");
    running_.reset(running.release());
}

void DeepThread::Join::operator()(Running* running) const {
    const std::unique_ptr<Running> ending(running);
    ::pthread_join(ending->thread, nullptr);
}

#endif

}  // namespace wh::utils
