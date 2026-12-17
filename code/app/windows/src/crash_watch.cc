// SPDX-License-Identifier: GPL-3.0-or-later
// Crash and hang reports on Windows (crash_watch.hh). A crash may have
// damaged the heap, and the C library and the symbol handler both use it,
// so the crashed thread does not write its own report: a reporter thread,
// started with the watch and waiting, writes the minidump and then the
// stack, while the crashed thread waits for it, 20 seconds at most. The
// report is written with WriteFile, its numbers put into text without
// allocating.
#include <wh/windows/crash_watch.hh>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>  // NOLINT(portability-restrict-system-includes): the hang watch sleeps between its looks at the main loop
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>  // NOLINT(portability-restrict-system-includes): the hang watch is a thread of its own

// NOLINTNEXTLINE(portability-restrict-system-includes): this library is the app's way into Windows
#include <windows.h>
// After <windows.h>, which it needs.
#include <dbghelp.h>

namespace wh::windows {

namespace {

constexpr std::size_t MOST_FRAMES = 64;
constexpr std::size_t ENDING_BYTES = 512;
constexpr std::size_t NAME_BYTES = MAX_PATH;
constexpr DWORD MOST_REPORT_MS = 20'000;
// Kept for the handler when the stack has overflowed.
constexpr ULONG STACK_RESERVE_BYTES = 64 * 1024;
constexpr SIZE_T REPORTER_STACK_BYTES = 1024 * 1024;
// Ours: "the program aborted".
constexpr DWORD ABORTED = 0xE0000ABE;
// Heap damage the system finds ends the program without the unhandled
// exception filter: only a vectored handler sees it.
constexpr DWORD HEAP_CORRUPTION = 0xC0000374;
constexpr std::int32_t LOOKS_A_HANG = 4;
constexpr std::int32_t MOST_LOOK_MS = 1'000;
constexpr std::int32_t LEAST_LOOK_MS = 10;
constexpr std::int32_t MS_A_SECOND = 1'000;
constexpr std::int32_t MS_A_TENTH = 100;
constexpr int DECIMAL = 10;
constexpr int HEXADECIMAL = 16;
// The digits of the largest 64-bit number, in any base from 2 up.
constexpr std::size_t MOST_DIGITS = 64;
// What the program ends with after a crash it reports itself, as abort()'s.
constexpr int CRASHED_STATUS = 3;

LONG WINAPI on_unhandled(EXCEPTION_POINTERS* pointers);

// The process's one watch. A crash handler has no object to be given, so
// it finds the watch here.
struct Watch {
    HANDLE log = INVALID_HANDLE_VALUE;
    std::wstring dump;
    std::string about;
    const std::atomic<std::uint64_t>* beats = nullptr;
    const std::atomic<const char*>* phase = nullptr;
    const std::atomic<bool>* waiting = nullptr;
    std::atomic<std::int32_t> hang_after_ms{0};
    std::atomic<std::int32_t> hang_again_ms{0};
    std::array<char, ENDING_BYTES> ending{};
    // The crash the reporter is woken for.
    std::atomic<bool> claimed{false};
    EXCEPTION_POINTERS* pointers = nullptr;
    DWORD crashed_thread = 0;
    const char* what = "";
    HANDLE wake = nullptr;
    HANDLE done = nullptr;
    DWORD reporter = 0;
    HANDLE main_thread = nullptr;
    // dbghelp is for one thread at a time: the reporter's or the hang watch's.
    SRWLOCK symbols = SRWLOCK_INIT;
    bool started = false;
};

Watch& the_watch() {
    static Watch watch;
    return watch;
}

class Out {
public:
    Out() {
        add(GetStdHandle(STD_ERROR_HANDLE));
        add(the_watch().log);
    }

    void text(std::string_view text) const {
        for (std::size_t index = 0; index < count_; ++index) {
            DWORD written = 0;
            WriteFile(files_.at(index), text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        }
    }

    void number(std::uint64_t value, int base = DECIMAL) const {
        std::array<char, MOST_DIGITS> digits{};
        const auto [end, error] = std::to_chars(digits.data(), digits.data() + digits.size(), value, base);
        if (error == std::errc{}) {
            text({digits.data(), static_cast<std::size_t>(end - digits.data())});
        }
    }

    void hex(std::uint64_t value) const {
        text("0x");
        number(value, HEXADECIMAL);
    }

private:
    void add(HANDLE file) {
        if (file != nullptr && file != INVALID_HANDLE_VALUE && count_ < files_.size()) {
            files_.at(count_) = file;
            ++count_;
        }
    }

    std::array<HANDLE, 2> files_{};
    std::size_t count_ = 0;
};

std::string_view base_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("\\/");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

// A thread's stack, newest first, from its registers: each frame's module
// and its offset there, which the build's .pdb is read at. The walk changes
// the registers it is given, so it is given a copy.
void write_frames(const Out& out, HANDLE thread, const CONTEXT& registers) {
    CONTEXT context = registers;
    Watch& watch = the_watch();
    AcquireSRWLockExclusive(&watch.symbols);
    const HANDLE process = GetCurrentProcess();
    SymRefreshModuleList(process);
    STACKFRAME64 frame{};
#if defined(_WIN64)
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
#else
    const DWORD machine = IMAGE_FILE_MACHINE_I386;
    frame.AddrPC.Offset = context.Eip;
    frame.AddrFrame.Offset = context.Ebp;
    frame.AddrStack.Offset = context.Esp;
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;
    for (std::size_t index = 0; index < MOST_FRAMES; ++index) {
        if (StackWalk64(machine, process, thread, &frame, &context, nullptr, SymFunctionTableAccess64,
                        SymGetModuleBase64, nullptr) == FALSE ||
            frame.AddrPC.Offset == 0) {
            break;
        }

        const DWORD64 at = frame.AddrPC.Offset;
        out.text("  [");
        out.number(index);
        out.text("] ");
        const DWORD64 base = SymGetModuleBase64(process, at);
        std::array<char, NAME_BYTES> name{};
        const DWORD size = base == 0 ? 0
                                     : GetModuleFileNameA(reinterpret_cast<HMODULE>(static_cast<std::uintptr_t>(base)),
                                                          name.data(), static_cast<DWORD>(name.size()));
        if (size == 0) {
            out.text("?? ");
            out.hex(at);
        } else {
            out.text(base_name({name.data(), size}));
            out.text(" +");
            out.hex(at - base);
        }

        out.text("\n");
    }

    ReleaseSRWLockExclusive(&watch.symbols);
}

// The reporter's work: the minidump first, then the stack into the log, each
// step on its own, so one failing leaves the others.
void report() {
    Watch& watch = the_watch();
    const Out out;
    out.text("\n* CRASH: ");
    out.text(watch.what);
    if (watch.pointers != nullptr) {
        out.text(" (code ");
        out.hex(watch.pointers->ExceptionRecord->ExceptionCode);
        out.text(" at ");
        out.hex(static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(watch.pointers->ExceptionRecord->ExceptionAddress)));
        out.text(")");
    }

    out.text("\n* ");
    out.text(watch.about);
    out.text("\n");
    if (watch.ending.front() != '\0') {
        out.text("* ");
        out.text(watch.ending.data());
        out.text("\n");
    }

    out.text("* the main loop was ");
    out.text(watch.phase != nullptr ? watch.phase->load() : "unknown");
    out.text("\n");
    if (!watch.dump.empty()) {
        const HANDLE file =
            CreateFileW(watch.dump.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        bool written = false;
        if (file != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION thrown{};
            thrown.ThreadId = watch.crashed_thread;
            thrown.ExceptionPointers = watch.pointers;
            thrown.ClientPointers = FALSE;
            const auto kind = static_cast<MINIDUMP_TYPE>(
                MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithUnloadedModules);
            written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, kind,
                                        watch.pointers != nullptr ? &thrown : nullptr, nullptr, nullptr) != FALSE;
            CloseHandle(file);
        }

        out.text(written ? "* CRASH: the crash file (a minidump) is written beside this log\n"
                         : "* CRASH: the crash file couldn't be written\n");
    }

    if (watch.pointers != nullptr) {
        out.text("* the stack, newest first:\n");
        const HANDLE thread = OpenThread(THREAD_ALL_ACCESS, FALSE, watch.crashed_thread);
        write_frames(out, thread != nullptr ? thread : GetCurrentThread(), *watch.pointers->ContextRecord);
        if (thread != nullptr) {
            CloseHandle(thread);
        }
    }

    out.text("* CRASH: end of report\n");
    if (watch.log != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(watch.log);
    }
}

// A report asked for while nothing crashed (report_crash), on a thread of
// its own.
DWORD WINAPI report_now(void* /*unused*/) {
    report();
    return 0;
}

DWORD WINAPI reporter(void* /*unused*/) {
    Watch& watch = the_watch();
    WaitForSingleObject(watch.wake, INFINITE);
    report();
    SetEvent(watch.done);
    return 0;
}

// Called on the thread that crashed: the reporter writes the report while it
// waits. One report: a second crash while one is written goes on to the
// system's own handling.
void crashed(EXCEPTION_POINTERS* pointers, const char* what) {
    Watch& watch = the_watch();
    if (watch.claimed.exchange(true)) {
        return;
    }

    watch.pointers = pointers;
    watch.crashed_thread = GetCurrentThreadId();
    watch.what = what;
    if (watch.wake != nullptr && watch.crashed_thread != watch.reporter) {
        SetEvent(watch.wake);
        WaitForSingleObject(watch.done, MOST_REPORT_MS);
    } else {
        report();
    }
}

// An abort, an exception nothing caught or a bad C library call, reported
// as a crash where it happened.
void crashed_here(const char* what) {
    CONTEXT context{};
    RtlCaptureContext(&context);
    EXCEPTION_RECORD record{};
    record.ExceptionCode = ABORTED;
#if defined(_WIN64)
    record.ExceptionAddress = reinterpret_cast<void*>(static_cast<std::uintptr_t>(context.Rip));
#else
    record.ExceptionAddress = reinterpret_cast<void*>(static_cast<std::uintptr_t>(context.Eip));
#endif
    EXCEPTION_POINTERS pointers{&record, &context};
    crashed(&pointers, what);
}

void keep_ending(std::string_view text) {
    std::array<char, ENDING_BYTES>& ending = the_watch().ending;
    const std::size_t size = std::min(text.size(), ending.size() - 1);
    std::copy_n(text.data(), size, ending.data());
    ending.at(size) = '\0';
}

void on_abort(int /*signal*/) { crashed_here("the program aborted"); }

[[noreturn]] void on_terminate() {
    if (const std::exception_ptr thrown = std::current_exception()) {
        try {
            std::rethrow_exception(thrown);
        } catch (const std::exception& error) {
            keep_ending(std::string("an exception nothing caught: ") + error.what());
        } catch (...) {
            keep_ending("an exception nothing caught, not a std::exception");
        }
    } else {
        keep_ending("std::terminate called with no exception");
    }

    crashed_here("an exception nothing caught (std::terminate)");
    std::_Exit(CRASHED_STATUS);
}

void on_invalid_parameter(const wchar_t* /*expression*/, const wchar_t* /*function*/, const wchar_t* /*file*/,
                          unsigned int /*line*/, std::uintptr_t /*reserved*/) {
    crashed_here("the C library was given a bad value (an invalid parameter)");
    std::_Exit(CRASHED_STATUS);
}

void on_pure_call() {
    crashed_here("a pure virtual function was called (an object used after it was destroyed?)");
    std::_Exit(CRASHED_STATUS);
}

LONG WINAPI on_vectored(EXCEPTION_POINTERS* pointers) {
    if (pointers->ExceptionRecord->ExceptionCode == HEAP_CORRUPTION) {
        crashed(pointers, "the heap was found damaged (heap corruption)");
    }

    return EXCEPTION_CONTINUE_SEARCH;
}

LONG WINAPI on_unhandled(EXCEPTION_POINTERS* pointers) {
    crashed(pointers, pointers->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW ? "a stack overflow"
                                                                                           : "the program crashed");
    return EXCEPTION_CONTINUE_SEARCH;
}

void write_seconds(const Out& out, std::int32_t ms) {
    out.number(static_cast<std::uint64_t>(ms / MS_A_SECOND));
    out.text(".");
    out.number(static_cast<std::uint64_t>((ms % MS_A_SECOND) / MS_A_TENTH));
    out.text(" s");
}

// The main thread paused just long enough to copy its registers, then its
// stack written from the copy: nothing is written while it is paused, as it
// may hold a lock the writing needs.
void write_main_stack(const Out& out) {
    Watch& watch = the_watch();
    CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL;
    bool copied = false;
    if (SuspendThread(watch.main_thread) != static_cast<DWORD>(-1)) {
        copied = GetThreadContext(watch.main_thread, &context) != FALSE;
        ResumeThread(watch.main_thread);
    }

    if (copied) {
        out.text("* HANG: the main thread's stack, newest first:\n");
        write_frames(out, watch.main_thread, context);
        out.text("* HANG: end of stack\n");
    }
}

// The hang watch's thread. Once a look it also puts the crash filter back
// if anything (a driver, a library) has put its own in its place.
[[noreturn]] void watch_hangs() {
    Watch& watch = the_watch();
    std::uint64_t last = 0;
    std::int32_t idle_ms = 0;
    std::int32_t reported_ms = 0;
    bool stuck = false;
    bool told_replaced = false;
    for (;;) {
        const std::int32_t after = watch.hang_after_ms.load();
        const std::int32_t look_ms = std::clamp(after / LOOKS_A_HANG, LEAST_LOOK_MS, MOST_LOOK_MS);
        std::this_thread::sleep_for(std::chrono::milliseconds(look_ms));
        const Out out;
        if (SetUnhandledExceptionFilter(on_unhandled) != on_unhandled && !told_replaced) {
            told_replaced = true;
            out.text("* CRASH: something replaced the crash handler; it is put back\n");
        }

        const std::uint64_t beats = watch.beats != nullptr ? watch.beats->load() : 0;
        const bool waiting = watch.waiting != nullptr && watch.waiting->load();
        if (after <= 0 || beats != last || beats == 0 || waiting) {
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
            out.text(watch.phase != nullptr ? watch.phase->load() : "unknown");
            out.text("\n");
            write_main_stack(out);
            if (watch.log != INVALID_HANDLE_VALUE) {
                FlushFileBuffers(watch.log);
            }
        }
    }
}

// The handlers, put in place at every call: something else may have put its
// own in their place since (a test framework does, around each test).
void install_handlers() {
    SetUnhandledExceptionFilter(on_unhandled);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::signal(SIGABRT, on_abort);
    std::set_terminate(on_terminate);
    _set_invalid_parameter_handler(on_invalid_parameter);
    _set_purecall_handler(on_pure_call);
}

// Once: the symbol handler, the reporter's thread and the hang watch's.
void start(Watch& watch) {
    const HANDLE process = GetCurrentProcess();
    SymSetOptions(SymGetOptions() | SYMOPT_DEFERRED_LOADS);
    SymInitialize(process, nullptr, TRUE);
    watch.wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    watch.done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (watch.wake != nullptr && watch.done != nullptr) {
        const HANDLE thread = CreateThread(nullptr, REPORTER_STACK_BYTES, reporter, nullptr, 0, &watch.reporter);
        if (thread != nullptr) {
            CloseHandle(thread);
        } else {
            watch.wake = nullptr;
        }
    }

    ULONG reserve = STACK_RESERVE_BYTES;
    SetThreadStackGuarantee(&reserve);
    AddVectoredExceptionHandler(1, on_vectored);
    DuplicateHandle(process, GetCurrentThread(), process, &watch.main_thread,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    std::thread(watch_hangs).detach();
}

}  // namespace

void watch_crashes(const CrashWatchOptions& options) {
    Watch& watch = the_watch();
    watch.dump = options.dump.wstring();
    watch.about = options.about;
    watch.beats = options.beats;
    watch.phase = options.phase;
    watch.waiting = options.waiting;
    const HANDLE log = options.log.empty() ? INVALID_HANDLE_VALUE
                                           : CreateFileW(options.log.c_str(), FILE_APPEND_DATA,
                                                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (watch.log != INVALID_HANDLE_VALUE) {
        CloseHandle(watch.log);
    }

    watch.log = log;
    watch.hang_after_ms.store(options.hang_after_ms);
    watch.hang_again_ms.store(options.hang_again_ms);
    install_handlers();
    if (!watch.started) {
        watch.started = true;
        start(watch);
    }
}

void report_crash(const char* what) {
    Watch& watch = the_watch();
    watch.pointers = nullptr;
    watch.what = what;
    // The minidump of a process can hang on the thread that asks for it, so
    // another thread writes the report while this one waits, as for a crash.
    // The reporter's thread is kept for a crash.
    const HANDLE thread = CreateThread(nullptr, REPORTER_STACK_BYTES, report_now, nullptr, 0, nullptr);
    if (thread == nullptr) {
        report();
        return;
    }

    WaitForSingleObject(thread, MOST_REPORT_MS);
    CloseHandle(thread);
}

}  // namespace wh::windows
