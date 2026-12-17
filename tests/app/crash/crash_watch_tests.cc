// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/crash/crash_watch.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <chrono>  // NOLINT(portability-restrict-system-includes): a hang is the main loop waiting
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>  // NOLINT(portability-restrict-system-includes): a hang is the main loop waiting

#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

using wh::testing::TempFolder;

namespace {

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// A user folder with this run's log, as the app has once its log has
// started, and the watch's options for it.
struct Watched {
    Watched() { std::ofstream(log, std::ios::binary) << "the log's first line\n"; }

    [[nodiscard]] wh::crash::CrashWatchOptions options(std::int32_t hang_after_ms = 0) const {
        return {.log = log,
                .crash_file = crash_file,
                .about = "Bait & Tackle 1.2.3 on a test",
                .hang_after_ms = hang_after_ms,
                .hang_again_ms = 60'000};
    }

    TempFolder folder{"wh-crash-watch"};
    std::filesystem::path log = folder.root() / "bait-and-tackle.log";
    std::filesystem::path crash_file = folder.root() / std::string(wh::crash::CRASH_FILE_NAME);
};

void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

}  // namespace

TEST_CASE("a crash's report goes into the log and the crash file", "[app crash]") {
    const Watched watched;
    wh::crash::watch_crashes(watched.options());
    wh::crash::set_phase("reporting a test's crash");
    wh::crash::report_crash("the test's own crash");

    const std::string log = read(watched.log);
    CHECK(log.starts_with("the log's first line\n"));
    CHECK(log.contains("* CRASH: the test's own crash"));
    CHECK(log.contains("* Bait & Tackle 1.2.3 on a test\n"));
    CHECK(log.contains("* the main loop was reporting a test's crash\n"));
    CHECK(log.contains("* CRASH: end of report\n"));
    CHECK(std::filesystem::file_size(watched.crash_file) > 0);
}

TEST_CASE("a main loop that stops beating has its stack added to the log, and its end too", "[app crash]") {
    const Watched watched;
    wh::crash::watch_crashes(watched.options(200));
    wh::crash::set_phase("waiting in a test");
    wh::crash::beat();
    wait_ms(1'500);
    // Beating again, for less than the time allowed: the watch, which looks
    // four times in it, sees the hang over.
    wh::crash::beat();
    wait_ms(120);
    wh::crash::watch_crashes(watched.options(0));

    const std::string log = read(watched.log);
    CHECK(log.contains("* HANG: no frame for "));
    CHECK(log.contains("; the main loop was waiting in a test\n"));
    CHECK(log.contains("* HANG: the main thread's stack, newest first:\n"));
    CHECK(log.contains("* HANG: end of stack\n"));
    CHECK(log.contains("* HANG: over; frames again after "));
}

TEST_CASE("a main loop that waits on purpose is not hung, however long it waits", "[app crash]") {
    const Watched watched;
    wh::crash::watch_crashes(watched.options(200));
    wh::crash::beat();
    wh::crash::wait_on_purpose("waiting for an event");
    wait_ms(1'000);
    wh::crash::beat();
    wh::crash::watch_crashes(watched.options(0));

    CHECK_FALSE(read(watched.log).contains("* HANG:"));
}

#ifndef _WIN32

namespace {

// The child's own end, as the program's would be: the signal it died of.
int child_signal(void (*crash)(const Watched&), const Watched& watched) {
    const pid_t child = ::fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        wh::crash::watch_crashes(watched.options());
        crash(watched);
        ::_exit(0);
    }

    int status = 0;
    REQUIRE(::waitpid(child, &status, 0) == child);
    REQUIRE(WIFSIGNALED(status));
    return WTERMSIG(status);
}

void throw_failure() { throw std::runtime_error("the test's own failure"); }

// An exception leaving a function that throws none ends the program with
// std::terminate, as one nothing catches does.
void end_with(void (*thrower)()) noexcept { thrower(); }

}  // namespace

TEST_CASE("a fault writes the crash file, its stack in it, and ends the program by its signal", "[app crash]") {
    const Watched watched;
    const int signal = child_signal(
        [](const Watched& /*watched*/) {
            wh::crash::set_phase("crashing on purpose");
            std::raise(SIGSEGV);
        },
        watched);
    CHECK(signal == SIGSEGV);

    const std::string crash = read(watched.crash_file);
    CHECK(crash.contains("* CRASH: a bad memory access (SIGSEGV)\n"));
    CHECK(crash.contains("* the main loop was crashing on purpose\n"));
    CHECK(crash.contains("  [0] "));
    CHECK(read(watched.log).contains("* CRASH: the report is also in "));
}

TEST_CASE("an exception nothing caught names its message in the crash file", "[app crash]") {
    const Watched watched;
    const int signal = child_signal([](const Watched& /*watched*/) { end_with(throw_failure); }, watched);
    CHECK(signal == SIGABRT);

    const std::string crash = read(watched.crash_file);
    CHECK(crash.contains("* CRASH: the program aborted (SIGABRT)\n"));
    CHECK(crash.contains("* an exception nothing caught: the test's own failure\n"));
}

#endif
