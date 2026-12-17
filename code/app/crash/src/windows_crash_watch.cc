// SPDX-License-Identifier: GPL-3.0-or-later
// Crash and hang reports on Windows: wh-app-windows' handlers, with the main
// loop's beats and phase kept here.
#include <wh/crash/crash_watch.hh>
#include <wh/windows/crash_watch.hh>

#include <atomic>
#include <cstdint>

namespace wh::crash {

namespace {

struct Loop {
    std::atomic<std::uint64_t> beats{0};
    std::atomic<const char*> phase{"starting"};
    std::atomic<bool> waiting{false};
};

Loop& the_loop() {
    static Loop loop;
    return loop;
}

}  // namespace

void watch_crashes(const CrashWatchOptions& options) {
    const Loop& loop = the_loop();
    windows::watch_crashes({.log = options.log,
                            .dump = options.crash_file,
                            .about = options.about,
                            .beats = &loop.beats,
                            .phase = &loop.phase,
                            .waiting = &loop.waiting,
                            .hang_after_ms = options.hang_after_ms,
                            .hang_again_ms = options.hang_again_ms});
}

void beat() {
    Loop& loop = the_loop();
    loop.waiting.store(false);
    loop.beats.fetch_add(1, std::memory_order_relaxed);
}

void set_phase(const char* phase) {
    Loop& loop = the_loop();
    loop.waiting.store(false);
    loop.phase.store(phase, std::memory_order_relaxed);
}

void wait_on_purpose(const char* phase) {
    Loop& loop = the_loop();
    loop.phase.store(phase, std::memory_order_relaxed);
    loop.waiting.store(true);
}

void report_crash(const char* what) { windows::report_crash(what); }

}  // namespace wh::crash
