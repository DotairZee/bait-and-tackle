// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/windows/single_run.hh>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <catch2/catch_test_macros.hpp>

#include <format>
#include <string>

// NOLINTNEXTLINE(portability-restrict-system-includes): the test looks for the mutex as an installer does
#include <windows.h>

namespace {

// Whether a mutex `name` is there, as an installer that waits for the app
// asks.
bool mutex_there(const std::wstring& name) {
    HANDLE found = OpenMutexW(SYNCHRONIZE, FALSE, name.c_str());
    if (found == nullptr) {
        return false;
    }
    CloseHandle(found);
    return true;
}

}  // namespace

TEST_CASE("the running mark is there while it lives, and gone after", "[app]") {
    // A name of the test's process alone: ctest runs the cases side by side.
    const std::wstring name = std::format(L"BaitAndTackleRunningTest{}", GetCurrentProcessId());
    CHECK_FALSE(mutex_there(name));
    {
        const wh::windows::RunningMark mark(name);
        CHECK(mark.held());
        CHECK(mutex_there(name));
    }
    CHECK_FALSE(mutex_there(name));
}

TEST_CASE("a program the shell can't find isn't started, and says why", "[app]") {
    const auto started = wh::windows::shell_start("C:\\no\\such\\program-at-all.exe", L"");
    REQUIRE_FALSE(started.has_value());
    CHECK(started.error().contains("error"));
}
