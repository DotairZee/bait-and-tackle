// SPDX-License-Identifier: GPL-3.0-or-later
// Crash and hang reports on Linux and macOS (crash_watch.hh). A signal
// handler may only make calls that are safe in one, so the report is written
// with write(2), from text kept ready beforehand, its numbers put into text
// by hand. backtrace() and dladdr() are the only way to the stack, though
// neither is on POSIX's list: backtrace() is called once as the watch
// starts, so its unwinder is loaded then and not in the handler.
#include <wh/crash/crash_watch.hh>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>  // NOLINT(portability-restrict-system-includes): the hang watch sleeps between its looks at the main loop
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <exception>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <thread>  // NOLINT(portability-restrict-system-includes): the hang watch is a thread of its own
#include <unistd.h>
#include <vector>

namespace wh::crash {

namespace {

constexpr std::size_t MOST_FRAMES = 64;
constexpr std::size_t PATH_BYTES = 4096;
constexpr std::size_t ABOUT_BYTES = 256;
constexpr std::size_t ENDING_BYTES = 512;
// The handler's own stack, so a stack overflow is reported too.
constexpr std::size_t HANDLER_STACK_BYTES = std::size_t{256} * 1024;
// A report stuck in a lock (a crash inside the memory allocator) still ends
// the program this many seconds later.
constexpr unsigned int MOST_REPORT_SECONDS = 5;
constexpr mode_t CRASH_FILE_MODE = S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH;
constexpr std::array CRASH_SIGNALS{SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGSEGV, SIGTRAP};
// Sent by the hang watch to the main thread, which writes its own stack.
constexpr int HANG_SIGNAL = SIGUSR2;
// The hang watch looks at the main loop four times in the time it allows,
// and at least once a second.
constexpr std::int32_t LOOKS_A_HANG = 4;
constexpr std::int32_t MOST_LOOK_MS = 1'000;
constexpr std::int32_t LEAST_LOOK_MS = 10;
constexpr std::int32_t MS_A_SECOND = 1'000;
constexpr std::int32_t MS_A_TENTH = 100;
constexpr unsigned int DECIMAL = 10;
constexpr unsigned int HEXADECIMAL = 16;

// Text kept for a handler, which reads it without allocating.
template <std::size_t BYTES>
class Text {
public:
    void set(std::string_view text) {
        size_ = std::min(text.size(), BYTES - 1);
        std::ranges::copy(text.substr(0, size_), bytes_.begin());
        bytes_.at(size_) = '\0';
    }

    [[nodiscard]] std::string_view view() const { return {bytes_.data(), size_}; }

    [[nodiscard]] const char* c_str() const { return bytes_.data(); }

private:
    std::array<char, BYTES> bytes_{};
    std::size_t size_ = 0;
};

// The process's one watch. A signal handler has no object to be given, so
// it finds the watch here.
struct Watch {
    Text<PATH_BYTES> crash_file;
    Text<ABOUT_BYTES> about;
    // How the program ended, when std::terminate ended it.
    Text<ENDING_BYTES> ending;
    std::atomic<int> log{-1};
    std::atomic<const char*> phase{"starting"};
    std::atomic<std::uint64_t> beats{0};
    std::atomic<bool> waiting{false};
    std::atomic<std::int32_t> hang_after_ms{0};
    std::atomic<std::int32_t> hang_again_ms{0};
    // One report: a second crash while one is written ends the program.
    std::atomic<bool> claimed{false};
    pthread_t main_thread{};
    bool started = false;
};

Watch& the_watch() {
    static Watch watch;
    return watch;
}

// The report's lines, written to each file it goes to.
class Out {
public:
    void add(int file) {
        if (file >= 0 && count_ < files_.size()) {
            files_.at(count_) = file;
            ++count_;
        }
    }

    void text(std::string_view text) const {
        for (std::size_t index = 0; index < count_; ++index) {
            std::string_view left = text;
            while (!left.empty()) {
                const ssize_t written = ::write(files_.at(index), left.data(), left.size());
                if (written <= 0) {
                    break;
                }

                left.remove_prefix(static_cast<std::size_t>(written));
            }
        }
    }

    void number(std::uintptr_t value, unsigned int base = DECIMAL) const {
        constexpr std::string_view DIGITS = "0123456789abcdef";
        std::array<char, sizeof(std::uintptr_t) * 3> digits{};
        std::size_t first = digits.size();
        do {
            --first;
            digits.at(first) = DIGITS.at(value % base);
            value /= base;
        } while (value != 0 && first > 0);
        text({digits.data() + first, digits.size() - first});
    }

    void hex(std::uintptr_t value) const {
        text("0x");
        number(value, HEXADECIMAL);
    }

private:
    std::array<int, 3> files_{-1, -1, -1};
    std::size_t count_ = 0;
};

std::uintptr_t address_of(const void* pointer) { return std::bit_cast<std::uintptr_t>(pointer); }

std::string_view base_name(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

// The calling thread's stack, newest first: each frame's module, its offset
// there (what the build's symbols are read at), and the nearest name the
// module exports.
void write_frames(const Out& out) {
    std::array<void*, MOST_FRAMES> frames{};
    const int count = ::backtrace(frames.data(), static_cast<int>(frames.size()));
    for (std::size_t index = 0; index < static_cast<std::size_t>(std::max(count, 0)); ++index) {
        const void* const at = frames.at(index);
        out.text("  [");
        out.number(index);
        out.text("] ");
        Dl_info info{};
        if (::dladdr(at, &info) == 0 || info.dli_fname == nullptr) {
            out.text("?? ");
            out.hex(address_of(at));
            out.text("\n");
            continue;
        }

        out.text(base_name(info.dli_fname));
        out.text(" +");
        out.hex(address_of(at) - address_of(info.dli_fbase));
        if (info.dli_sname != nullptr) {
            out.text(" ");
            out.text(info.dli_sname);
            out.text(" +");
            out.hex(address_of(at) - address_of(info.dli_saddr));
        }

        out.text("\n");
    }
}

std::string_view crash_headline(int signal) {
    switch (signal) {
    case SIGABRT:
        return "the program aborted (SIGABRT)";
    case SIGBUS:
        return "a bad memory access (SIGBUS)";
    case SIGFPE:
        return "an arithmetic fault, such as a division by zero (SIGFPE)";
    case SIGILL:
        return "an illegal instruction (SIGILL)";
    case SIGSEGV:
        return "a bad memory access (SIGSEGV)";
    default:
        return "a trap (SIGTRAP)";
    }
}

void report(std::string_view what) {
    const Watch& watch = the_watch();
    Out out;
    out.add(STDERR_FILENO);
    out.add(watch.log.load());
    const int crash_file = ::creat(watch.crash_file.c_str(), CRASH_FILE_MODE);
    out.add(crash_file);
    out.text("\n* CRASH: ");
    out.text(what);
    out.text("\n* ");
    out.text(watch.about.view());
    out.text("\n");
    if (!watch.ending.view().empty()) {
        out.text("* ");
        out.text(watch.ending.view());
        out.text("\n");
    }

    out.text("* the main loop was ");
    out.text(watch.phase.load());
    out.text("\n* the stack, newest first:\n");
    write_frames(out);
    out.text("* CRASH: end of report\n");
    if (crash_file >= 0) {
        ::close(crash_file);
        Out log;
        log.add(STDERR_FILENO);
        log.add(watch.log.load());
        log.text("* CRASH: the report is also in ");
        log.text(watch.crash_file.view());
        log.text("\n");
    }
}

void on_crash_signal(int signal) {
    ::alarm(MOST_REPORT_SECONDS);
    if (!the_watch().claimed.exchange(true)) {
        report(crash_headline(signal));
    }

    // The handler was taken off as it ran (SA_RESETHAND): the signal sent
    // again ends the program as it would have ended, once this returns.
    ::raise(signal);
}

void on_hang_signal(int /*signal*/) {
    Out out;
    out.add(STDERR_FILENO);
    out.add(the_watch().log.load());
    out.text("* HANG: the main thread's stack, newest first:\n");
    write_frames(out);
    out.text("* HANG: end of stack\n");
}

// std::terminate's message is kept for the report SIGABRT then writes.
[[noreturn]] void on_terminate() {
    Watch& watch = the_watch();
    if (const std::exception_ptr thrown = std::current_exception()) {
        try {
            std::rethrow_exception(thrown);
        } catch (const std::exception& error) {
            watch.ending.set(std::string("an exception nothing caught: ") + error.what());
        } catch (...) {
            watch.ending.set("an exception nothing caught, not a std::exception");
        }
    } else {
        watch.ending.set("std::terminate called with no exception");
    }

    std::abort();
}

// A hang's seconds, to a tenth.
void write_seconds(const Out& out, std::int32_t ms) {
    out.number(static_cast<std::uintptr_t>(ms / MS_A_SECOND));
    out.text(".");
    out.number(static_cast<std::uintptr_t>((ms % MS_A_SECOND) / MS_A_TENTH));
    out.text(" s");
}

// The hang watch's thread: when the main loop has not beaten for the time
// allowed, the main thread is sent HANG_SIGNAL, and writes its own stack.
[[noreturn]] void watch_hangs() {
    Watch& watch = the_watch();
    std::uint64_t last = 0;
    std::int32_t idle_ms = 0;
    std::int32_t reported_ms = 0;
    bool stuck = false;
    for (;;) {
        const std::int32_t after = watch.hang_after_ms.load();
        const std::int32_t look_ms = std::clamp(after / LOOKS_A_HANG, LEAST_LOOK_MS, MOST_LOOK_MS);
        std::this_thread::sleep_for(std::chrono::milliseconds(look_ms));
        const std::uint64_t beats = watch.beats.load();
        Out out;
        out.add(STDERR_FILENO);
        out.add(watch.log.load());
        if (after <= 0 || beats != last || beats == 0 || watch.waiting.load()) {
            if (stuck) {
                out.text("* HANG: over; frames again after ");
                write_seconds(out, idle_ms);
                out.text("\n");
            }

            last = beats;
            idle_ms = 0;
            stuck = false;
            continue;
        }

        idle_ms += look_ms;
        if ((!stuck && idle_ms >= after) || (stuck && idle_ms - reported_ms >= watch.hang_again_ms.load())) {
            stuck = true;
            reported_ms = idle_ms;
            out.text("* HANG: no frame for ");
            write_seconds(out, idle_ms);
            out.text("; the main loop was ");
            out.text(watch.phase.load());
            out.text("\n");
            ::pthread_kill(watch.main_thread, HANG_SIGNAL);
        }
    }
}

// The handlers, put in place at every call: something else may have put its
// own in their place since (a test framework does, around each test).
void install_handlers() {
    static std::vector<char> handler_stack(HANDLER_STACK_BYTES);
    stack_t stack{};
    stack.ss_sp = handler_stack.data();
    stack.ss_size = handler_stack.size();
    ::sigaltstack(&stack, nullptr);

    struct sigaction crashed{};
    crashed.sa_handler = on_crash_signal;
    crashed.sa_flags = static_cast<int>(SA_ONSTACK | SA_RESETHAND);
    sigemptyset(&crashed.sa_mask);  // a macro on macOS, so not ::sigemptyset
    for (const int signal : CRASH_SIGNALS) {
        ::sigaction(signal, &crashed, nullptr);
    }

    struct sigaction hung{};
    hung.sa_handler = on_hang_signal;
    hung.sa_flags = SA_ONSTACK | SA_RESTART;
    sigemptyset(&hung.sa_mask);
    ::sigaction(HANG_SIGNAL, &hung, nullptr);
    std::set_terminate(on_terminate);
}

// Once: the unwinder loaded now, not in a handler, and the hang watch's
// thread started, watching the thread that called.
void start(Watch& watch) {
    std::array<void*, 1> warm{};
    static_cast<void>(::backtrace(warm.data(), static_cast<int>(warm.size())));
    watch.main_thread = ::pthread_self();
    std::thread(watch_hangs).detach();
}

}  // namespace

void watch_crashes(const CrashWatchOptions& options) {
    Watch& watch = the_watch();
    watch.crash_file.set(options.crash_file.native());
    watch.about.set(options.about);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): open(2) is the C library's; its mode goes unused here
    const int log = options.log.empty() ? -1 : ::open(options.log.c_str(), O_WRONLY | O_APPEND | O_CLOEXEC);
    if (const int earlier = watch.log.exchange(log); earlier >= 0) {
        ::close(earlier);
    }

    watch.hang_after_ms.store(options.hang_after_ms);
    watch.hang_again_ms.store(options.hang_again_ms);
    install_handlers();
    if (!watch.started) {
        watch.started = true;
        start(watch);
    }
}

void beat() {
    Watch& watch = the_watch();
    watch.waiting.store(false);
    watch.beats.fetch_add(1, std::memory_order_relaxed);
}

void set_phase(const char* phase) {
    Watch& watch = the_watch();
    watch.waiting.store(false);
    watch.phase.store(phase, std::memory_order_relaxed);
}

void wait_on_purpose(const char* phase) {
    Watch& watch = the_watch();
    watch.phase.store(phase, std::memory_order_relaxed);
    watch.waiting.store(true);
}

void report_crash(const char* what) { report(what); }

}  // namespace wh::crash
