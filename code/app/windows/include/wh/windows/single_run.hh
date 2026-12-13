// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

// Windows only: wh-app-windows is built on Windows alone.
namespace wh::windows {

// A named mutex held while it lives: how a program that waits for the app,
// as the Bait & Tackle installer does before it replaces the app, knows the
// app is still running. Closed as it goes.
class RunningMark {
public:
    explicit RunningMark(std::wstring_view name);
    ~RunningMark();

    RunningMark(const RunningMark&) = delete;
    RunningMark(RunningMark&&) = delete;
    RunningMark& operator=(const RunningMark&) = delete;
    RunningMark& operator=(RunningMark&&) = delete;

    [[nodiscard]] bool held() const { return handle_ != nullptr; }

private:
    void* handle_ = nullptr;
};

// Starts the program `program` with `parameters` through the shell, which
// asks for an administrator's consent first when the program needs it, as an
// installer for every user of the machine does; it runs on its own.
[[nodiscard]] std::expected<void, std::string> shell_start(const std::filesystem::path& program,
                                                           std::wstring_view parameters);

}  // namespace wh::windows
