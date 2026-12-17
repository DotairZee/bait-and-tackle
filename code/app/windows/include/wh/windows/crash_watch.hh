// SPDX-License-Identifier: GPL-3.0-or-later
// Crash and hang reports on Windows, for wh::crash::watch_crashes. A crash
// writes a minidump (the program's threads, stacks and modules, read with
// the build's .pdb) and adds the crashed thread's stack to the log; a main
// loop with no beat for the time allowed has its stack added to the log.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>

// Windows only: wh-app-windows is built on Windows alone.
namespace wh::windows {

struct CrashWatchOptions {
    std::filesystem::path log;
    std::filesystem::path dump;
    std::string about;
    // The main loop's beats and what it is doing, kept by wh::crash.
    const std::atomic<std::uint64_t>* beats = nullptr;
    const std::atomic<const char*>* phase = nullptr;
    // Set while the main loop waits on purpose: no hang then.
    const std::atomic<bool>* waiting = nullptr;
    // 0 watches for no hang.
    std::int32_t hang_after_ms = 0;
    std::int32_t hang_again_ms = 0;
};

// From now on a crash is reported: a fault, heap damage the system finds,
// an abort, an exception nothing caught, a bad C library call. And a hang.
// Called again, the reports go where `options` say.
void watch_crashes(const CrashWatchOptions& options);

// The report a crash writes, written now, and the program goes on.
void report_crash(const char* what);

}  // namespace wh::windows
