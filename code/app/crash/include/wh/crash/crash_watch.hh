// SPDX-License-Identifier: GPL-3.0-or-later
// Crash and hang reports (owner, 2026-12-16: a crash after a match left
// nothing but libc++'s one line). A crash writes the crash file in the user
// folder and adds its report to the run's log; a main loop that has stopped
// beating has its stack added to the log. The General section's Report a
// problem zips them for the people who make the game (crash_report.hh).
//
// On Linux and macOS the crash file is the report as text: what happened
// (the signal, an uncaught exception's message), what the main loop was
// doing, and the crashed thread's stack, each frame its module and its
// offset there, for the build's symbols. On Windows it is a minidump, the
// stack going into the log (wh::windows::watch_crashes).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace wh::crash {

// The crash file's name in the user folder.
#ifdef _WIN32
inline constexpr std::string_view CRASH_FILE_NAME = "bait-and-tackle-crash.dmp";
#else
inline constexpr std::string_view CRASH_FILE_NAME = "bait-and-tackle-crash.txt";
#endif

struct CrashWatchOptions {
    // The run's log: a crash's report and a hang's stack are added to it.
    std::filesystem::path log;
    // Written at a crash, in place of the last one's.
    std::filesystem::path crash_file;
    // The program, its version and the system, the report's first line.
    std::string about;
    // A main loop with no beat for this long is reported, and again each
    // `hang_again_ms` while it stays stuck; 0 watches for none.
    std::int32_t hang_after_ms = 8'000;
    std::int32_t hang_again_ms = 20'000;
};

// From now on a crash is reported (a fault, an abort, an exception nothing
// caught), and a hang. Called again, the reports go where `options` say.
void watch_crashes(const CrashWatchOptions& options);

// The main loop has finished a frame: it is not hung.
void beat();

// What the main loop is doing, named in a crash's or hang's report: text
// that lasts as long as the program, as a literal does.
void set_phase(const char* phase);

// The main loop waits on purpose, however long, as a minimized window's
// does for an event: no hang is reported until its next beat or phase.
void wait_on_purpose(const char* phase);

// The report a crash writes, written now, with `what` as what happened,
// and the program goes on: a test's, and BAIT_AND_TACKLE_TEST_CRASH_FILE's.
void report_crash(const char* what);

}  // namespace wh::crash
